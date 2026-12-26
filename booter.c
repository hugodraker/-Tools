//gcc -O2 -Wall -Wextra booter.c -o booter.exe -mwindows -lcomctl32
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <commctrl.h>
#include <winioctl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define IDC_COMBO_DRIVE   101
#define IDC_EDIT_LOADER   102
#define IDC_BTN_BROWSE    103
#define IDC_CHK_COPY_GRLDR 104
#define IDC_EDIT_GRLDR    105
#define IDC_BTN_GRLDR     106
#define IDC_BTN_INSTALL   107
#define IDC_EDIT_LOG      108

typedef struct {
    char rootPath[8];          /* e.g. "E:\\" */
    char volDevice[16];        /* e.g. "\\\\.\\E:" */
    int  physicalDrive;        /* e.g. 1 for PhysicalDrive1 */
    ULONGLONG sizeBytes;
} DriveEntry;

static DriveEntry g_drives[32];
static int g_driveCount = 0;

static HWND g_hComboDrive, g_hEditLoader, g_hChkCopy, g_hEditGrldr, g_hEditLog;

static void AppendLog(const char *msg) {
    int len = GetWindowTextLengthA(g_hEditLog);
    SendMessageA(g_hEditLog, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    SendMessageA(g_hEditLog, EM_REPLACESEL, FALSE, (LPARAM)msg);
    SendMessageA(g_hEditLog, EM_REPLACESEL, FALSE, (LPARAM)"\r\n");
}

static int ResolvePhysicalDriveNumber(const char *rootLetter, int *outPhysNum) {
    char volPath[32];
    snprintf(volPath, sizeof(volPath), "\\\\.\\%c:", rootLetter[0]);

    HANDLE hVol = CreateFileA(
        volPath,
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        NULL,
        OPEN_EXISTING,
        0,
        NULL
    );
    if (hVol == INVALID_HANDLE_VALUE) return 0;

    VOLUME_DISK_EXTENTS extents;
    DWORD bytesReturned = 0;
    BOOL ok = DeviceIoControl(
        hVol,
        IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS,
        NULL, 0,
        &extents, sizeof(extents),
        &bytesReturned,
        NULL
    );
    CloseHandle(hVol);

    if (!ok || extents.NumberOfDiskExtents < 1) return 0;
    *outPhysNum = (int)extents.Extents[0].DiskNumber;
    return 1;
}

static void PopulateDrives(HWND hCombo) {
    SendMessageA(hCombo, CB_RESETCONTENT, 0, 0);
    g_driveCount = 0;

    DWORD mask = GetLogicalDrives();
    for (int i = 0; i < 26 && g_driveCount < 32; i++) {
        if (!(mask & (1u << i))) continue;

        char root[8];
        snprintf(root, sizeof(root), "%c:\\", 'A' + i);

        UINT type = GetDriveTypeA(root);
        if (type != DRIVE_REMOVABLE && type != DRIVE_FIXED) continue;

        int physNum = -1;
        if (!ResolvePhysicalDriveNumber(root, &physNum)) continue;
        if (physNum <= 0) continue; /* Skip PhysicalDrive0 safety guard */

        ULARGE_INTEGER freeBytes, totalBytes, totalFree;
        ULONGLONG sizeBytes = 0;
        if (GetDiskFreeSpaceExA(root, &freeBytes, &totalBytes, &totalFree)) {
            sizeBytes = totalBytes.QuadPart;
        }

        DriveEntry *d = &g_drives[g_driveCount];
        snprintf(d->rootPath, sizeof(d->rootPath), "%s", root);
        snprintf(d->volDevice, sizeof(d->volDevice), "\\\\.\\%c:", 'A' + i);
        d->physicalDrive = physNum;
        d->sizeBytes = sizeBytes;

        char label[128];
        double gb = (double)sizeBytes / (1024.0 * 1024.0 * 1024.0);
        snprintf(
            label, sizeof(label),
            "%s  (PhysicalDrive%d, %.1f GB, %s)",
            root, physNum, gb, (type == DRIVE_REMOVABLE) ? "Removable" : "Fixed"
        );
        SendMessageA(hCombo, CB_ADDSTRING, 0, (LPARAM)label);
        g_driveCount++;
    }

    if (g_driveCount > 0) {
        SendMessageA(hCombo, CB_SETCURSEL, 0, 0);
    } else {
        SendMessageA(hCombo, CB_ADDSTRING, 0, (LPARAM)"No eligible USB drives found");
        SendMessageA(hCombo, CB_SETCURSEL, 0, 0);
    }
}

static void BrowseFile(HWND hwnd, HWND hTargetEdit, const char *filter) {
    char path[MAX_PATH] = {0};
    OPENFILENAMEA ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;

    if (GetOpenFileNameA(&ofn)) {
        SetWindowTextA(hTargetEdit, path);
    }
}

static int CopyLoaderToRoot(const char *srcPath, const char *driveRoot, const char *destName) {
    char dstPath[MAX_PATH];
    snprintf(dstPath, sizeof(dstPath), "%s%s", driveRoot, destName);
    if (!CopyFileA(srcPath, dstPath, FALSE)) {
        return 0;
    }
    return 1;
}

static int InstallMbrNonDestructive(const DriveEntry *drv, const char *mbrFilePath) {
    /* 1. Read 512-byte loader image (e.g., grldr.mbr) */
    HANDLE hMbrSrc = CreateFileA(
        mbrFilePath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL
    );
    if (hMbrSrc == INVALID_HANDLE_VALUE) {
        AppendLog("ERROR: Cannot open MBR loader file.");
        return 0;
    }

    BYTE newBoot[512];
    DWORD readBytes = 0;
    if (!ReadFile(hMbrSrc, newBoot, 512, &readBytes, NULL) || readBytes != 512) {
        CloseHandle(hMbrSrc);
        AppendLog("ERROR: MBR loader must be at least 512 bytes.");
        return 0;
    }
    CloseHandle(hMbrSrc);

    /* 2. Lock & dismount volume so Windows flushes pending writes */
    HANDLE hVol = CreateFileA(
        drv->volDevice,
        GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        NULL, OPEN_EXISTING, 0, NULL
    );
    DWORD dummy = 0;
    BOOL locked = FALSE;
    if (hVol != INVALID_HANDLE_VALUE) {
        locked = DeviceIoControl(hVol, FSCTL_LOCK_VOLUME, NULL, 0, NULL, 0, &dummy, NULL);
        if (locked) {
            DeviceIoControl(hVol, FSCTL_DISMOUNT_VOLUME, NULL, 0, NULL, 0, &dummy, NULL);
        }
    }

    /* 3. Open PhysicalDriveN */
    char physPath[32];
    snprintf(physPath, sizeof(physPath), "\\\\.\\PhysicalDrive%d", drv->physicalDrive);

    HANDLE hDisk = CreateFileA(
        physPath,
        GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        NULL, OPEN_EXISTING, 0, NULL
    );
    if (hDisk == INVALID_HANDLE_VALUE) {
        AppendLog("ERROR: Failed to open PhysicalDrive (run as Administrator).");
        if (hVol != INVALID_HANDLE_VALUE) CloseHandle(hVol);
        return 0;
    }

    /* 4. Read existing MBR */
    BYTE oldMbr[512];
    LARGE_INTEGER zero = {0};
    if (!SetFilePointerEx(hDisk, zero, NULL, FILE_BEGIN) ||
        !ReadFile(hDisk, oldMbr, 512, &readBytes, NULL) || readBytes != 512) {
        AppendLog("ERROR: Failed to read existing MBR.");
        CloseHandle(hDisk);
        if (hVol != INVALID_HANDLE_VALUE) CloseHandle(hVol);
        return 0;
    }

    /* Verify MBR signature 0x55AA */
    if (oldMbr[510] != 0x55 || oldMbr[511] != 0xAA) {
        AppendLog("ERROR: Existing sector 0 does not have a valid 0x55AA MBR signature.");
        CloseHandle(hDisk);
        if (hVol != INVALID_HANDLE_VALUE) CloseHandle(hVol);
        return 0;
    }

    /* 5. Preserve disk signature (0x1B8..0x1BF) & partition table (0x1BE..0x1FF) */
    memcpy(&newBoot[0x1B8], &oldMbr[0x1B8], 0x200 - 0x1B8);
    newBoot[510] = 0x55;
    newBoot[511] = 0xAA;

    /* 6. Write updated MBR */
    DWORD written = 0;
    BOOL wrote = SetFilePointerEx(hDisk, zero, NULL, FILE_BEGIN) &&
                 WriteFile(hDisk, newBoot, 512, &written, NULL) &&
                 written == 512;

    FlushFileBuffers(hDisk);
    CloseHandle(hDisk);

    if (hVol != INVALID_HANDLE_VALUE) {
        if (locked) {
            DeviceIoControl(hVol, FSCTL_UNLOCK_VOLUME, NULL, 0, NULL, 0, &dummy, NULL);
        }
        CloseHandle(hVol);
    }

    if (!wrote) {
        AppendLog("ERROR: Failed to write MBR sector.");
        return 0;
    }

    AppendLog("OK: MBR updated while preserving partition table.");
    return 1;
}

static void OnInstall(HWND hwnd) {
    int sel = (int)SendMessageA(g_hComboDrive, CB_GETCURSEL, 0, 0);
    if (sel < 0 || sel >= g_driveCount) {
        MessageBoxA(hwnd, "Select a valid USB drive first.", "Error", MB_ICONERROR);
        return;
    }

    char mbrPath[MAX_PATH] = {0};
    GetWindowTextA(g_hEditLoader, mbrPath, MAX_PATH);
    if (mbrPath[0] == '\0') {
        MessageBoxA(hwnd, "Select an MBR loader file (e.g., grldr.mbr).", "Error", MB_ICONERROR);
        return;
    }

    DriveEntry *drv = &g_drives[sel];
    char confirmMsg[512];
    snprintf(
        confirmMsg, sizeof(confirmMsg),
        "Install MBR loader onto %s (PhysicalDrive%d)?\n\n"
        "Existing files and partition table will be preserved, "
        "but sector 0 boot code will be replaced.",
        drv->rootPath, drv->physicalDrive
    );
    if (MessageBoxA(hwnd, confirmMsg, "Confirm Bootloader Install", MB_YESNO | MB_ICONWARNING) != IDYES) {
        return;
    }

    if (SendMessageA(g_hChkCopy, BM_GETCHECK, 0, 0) == BST_CHECKED) {
        char grldrPath[MAX_PATH] = {0};
        GetWindowTextA(g_hEditGrldr, grldrPath, MAX_PATH);
        if (grldrPath[0] != '\0') {
            if (CopyLoaderToRoot(grldrPath, drv->rootPath, "grldr")) {
                AppendLog("OK: Copied grldr to USB root (no format).");
            } else {
                AppendLog("ERROR: Failed to copy grldr to USB root.");
                return;
            }
        }
    }

    if (InstallMbrNonDestructive(drv, mbrPath)) {
        AppendLog("DONE: USB drive is now configured for legacy booting.");
        MessageBoxA(hwnd, "Bootloader installed successfully.", "Success", MB_ICONINFORMATION);
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        CreateWindowA("STATIC", "Target USB Drive:", WS_CHILD | WS_VISIBLE,
                      16, 18, 120, 20, hwnd, NULL, NULL, NULL);
        g_hComboDrive = CreateWindowA("COMBOBOX", NULL,
                                      WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
                                      145, 14, 430, 200, hwnd, (HMENU)IDC_COMBO_DRIVE, NULL, NULL);
        PopulateDrives(g_hComboDrive);

        CreateWindowA("STATIC", "MBR Loader (.mbr):", WS_CHILD | WS_VISIBLE,
                      16, 54, 125, 20, hwnd, NULL, NULL, NULL);
        g_hEditLoader = CreateWindowA("EDIT", "",
                                      WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                                      145, 50, 345, 24, hwnd, (HMENU)IDC_EDIT_LOADER, NULL, NULL);
        CreateWindowA("BUTTON", "Browse...", WS_CHILD | WS_VISIBLE,
                      498, 50, 77, 24, hwnd, (HMENU)IDC_BTN_BROWSE, NULL, NULL);

        g_hChkCopy = CreateWindowA("BUTTON", "Copy loader stage2 to root as grldr",
                                   WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                                   145, 84, 280, 22, hwnd, (HMENU)IDC_CHK_COPY_GRLDR, NULL, NULL);
        SendMessageA(g_hChkCopy, BM_SETCHECK, BST_CHECKED, 0);

        CreateWindowA("STATIC", "Stage2 File (grldr):", WS_CHILD | WS_VISIBLE,
                      16, 118, 125, 20, hwnd, NULL, NULL, NULL);
        g_hEditGrldr = CreateWindowA("EDIT", "",
                                      WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                                      145, 114, 345, 24, hwnd, (HMENU)IDC_EDIT_GRLDR, NULL, NULL);
        CreateWindowA("BUTTON", "Browse...", WS_CHILD | WS_VISIBLE,
                      498, 114, 77, 24, hwnd, (HMENU)IDC_BTN_GRLDR, NULL, NULL);

        CreateWindowA("BUTTON", "Install Legacy Bootloader", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                      145, 152, 210, 32, hwnd, (HMENU)IDC_BTN_INSTALL, NULL, NULL);

        g_hEditLog = CreateWindowA("EDIT", "",
                                    WS_CHILD | WS_VISIBLE | WS_BORDER | WS_VSCROLL |
                                    ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                                    16, 198, 559, 175, hwnd, (HMENU)IDC_EDIT_LOG, NULL, NULL);
        AppendLog("Ready. Select a USB drive and loader files.");
        break;
    }
    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case IDC_BTN_BROWSE:
            BrowseFile(hwnd, g_hEditLoader, "MBR Loader (*.mbr;*.bin)\0*.mbr;*.bin\0All Files (*.*)\0*.*\0");
            break;
        case IDC_BTN_GRLDR:
            BrowseFile(hwnd, g_hEditGrldr, "All Files (*.*)\0*.*\0");
            break;
        case IDC_BTN_INSTALL:
            OnInstall(hwnd);
            break;
        }
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        break;
    default:
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
    return 0;
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow) {
    (void)hPrev; (void)lpCmd;
    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

    WNDCLASSA wc = {0};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = "BootUsbGuiClass";
    RegisterClassA(&wc);

    HWND hwnd = CreateWindowA(
        "BootUsbGuiClass",
        "Non-Destructive Legacy USB Bootloader Installer",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 608, 425,
        NULL, NULL, hInst, NULL
    );
    ShowWindow(hwnd, nShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return (int)msg.wParam;
}