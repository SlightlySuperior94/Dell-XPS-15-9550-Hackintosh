/*
 * efi.h - the few UEFI 2.x types and protocols XPSBios.efi uses (from the UEFI specification, written out by hand so
 * the tool builds with nothing but clang + lld-link). Built for x86_64-unknown-windows: the Microsoft x64 calling
 * convention is the target's default, which is the UEFI one.
 */
#ifndef XPS_EFI_H
#define XPS_EFI_H

typedef unsigned char UINT8;
typedef unsigned short UINT16;
typedef unsigned int UINT32;
typedef unsigned long long UINT64;
typedef signed long long INT64;
typedef UINT64 UINTN;
typedef UINT8 BOOLEAN;
typedef unsigned short CHAR16;
typedef char CHAR8;
typedef void VOID;
typedef UINTN EFI_STATUS;
typedef VOID *EFI_HANDLE;
typedef VOID *EFI_EVENT;

#define EFIAPI
#define EFI_SUCCESS 0
#define EFI_ERR(n) (0x8000000000000000ULL | (n))
#define EFI_INVALID_PARAMETER EFI_ERR(2)
#define EFI_UNSUPPORTED EFI_ERR(3)
#define EFI_BUFFER_TOO_SMALL EFI_ERR(5)
#define EFI_NOT_FOUND EFI_ERR(14)
#define EFI_ACCESS_DENIED EFI_ERR(15)
#define EFI_ABORTED EFI_ERR(21)
#define EFI_ERROR(s) (((INT64)(s)) < 0)

typedef struct { UINT32 d1; UINT16 d2, d3; UINT8 d4[8]; } EFI_GUID;

typedef struct { UINT64 Signature; UINT32 Revision, HeaderSize, CRC32, Reserved; } EFI_TABLE_HEADER;

typedef struct { UINT16 ScanCode; CHAR16 UnicodeChar; } EFI_INPUT_KEY;
#define SCAN_UP 0x01
#define SCAN_DOWN 0x02
#define SCAN_PAGE_UP 0x09
#define SCAN_PAGE_DOWN 0x0A
#define SCAN_ESC 0x17

typedef struct EFI_SIMPLE_TEXT_INPUT_PROTOCOL {
	EFI_STATUS (EFIAPI *Reset)(struct EFI_SIMPLE_TEXT_INPUT_PROTOCOL *, BOOLEAN);
	EFI_STATUS (EFIAPI *ReadKeyStroke)(struct EFI_SIMPLE_TEXT_INPUT_PROTOCOL *, EFI_INPUT_KEY *);
	EFI_EVENT WaitForKey;
} EFI_SIMPLE_TEXT_INPUT_PROTOCOL;

typedef struct { int MaxMode, Mode, Attribute, CursorColumn, CursorRow; BOOLEAN CursorVisible; } SIMPLE_TEXT_OUTPUT_MODE;
typedef struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL {
	EFI_STATUS (EFIAPI *Reset)(struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *, BOOLEAN);
	EFI_STATUS (EFIAPI *OutputString)(struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *, CHAR16 *);
	EFI_STATUS (EFIAPI *TestString)(struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *, CHAR16 *);
	EFI_STATUS (EFIAPI *QueryMode)(struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *, UINTN, UINTN *, UINTN *);
	EFI_STATUS (EFIAPI *SetMode)(struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *, UINTN);
	EFI_STATUS (EFIAPI *SetAttribute)(struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *, UINTN);
	EFI_STATUS (EFIAPI *ClearScreen)(struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *);
	EFI_STATUS (EFIAPI *SetCursorPosition)(struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *, UINTN, UINTN);
	EFI_STATUS (EFIAPI *EnableCursor)(struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *, BOOLEAN);
	SIMPLE_TEXT_OUTPUT_MODE *Mode;
} EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL;
#define EFI_LIGHTGRAY 0x07
#define EFI_WHITE 0x0F
#define EFI_YELLOW 0x0E
#define EFI_LIGHTGREEN 0x0A
#define EFI_LIGHTRED 0x0C
#define EFI_LIGHTCYAN 0x0B

typedef struct { UINT16 Year; UINT8 Month, Day, Hour, Minute, Second, Pad1; UINT32 Nanosecond; short TimeZone; UINT8 Daylight, Pad2; } EFI_TIME;

typedef struct {
	EFI_TABLE_HEADER Hdr;
	EFI_STATUS (EFIAPI *GetTime)(EFI_TIME *, VOID *);
	VOID *SetTime, *GetWakeupTime, *SetWakeupTime, *SetVirtualAddressMap, *ConvertPointer;
	EFI_STATUS (EFIAPI *GetVariable)(CHAR16 *, EFI_GUID *, UINT32 *, UINTN *, VOID *);
	EFI_STATUS (EFIAPI *GetNextVariableName)(UINTN *, CHAR16 *, EFI_GUID *);
	EFI_STATUS (EFIAPI *SetVariable)(CHAR16 *, EFI_GUID *, UINT32, UINTN, VOID *);
	VOID *GetNextHighMonotonicCount;
	VOID (EFIAPI *ResetSystem)(UINTN, EFI_STATUS, UINTN, VOID *);
	VOID *UpdateCapsule, *QueryCapsuleCapabilities, *QueryVariableInfo;
} EFI_RUNTIME_SERVICES;

typedef struct {
	EFI_TABLE_HEADER Hdr;
	VOID *RaiseTPL, *RestoreTPL, *AllocatePages, *FreePages, *GetMemoryMap;
	EFI_STATUS (EFIAPI *AllocatePool)(UINT32, UINTN, VOID **);
	EFI_STATUS (EFIAPI *FreePool)(VOID *);
	VOID *CreateEvent, *SetTimer;
	EFI_STATUS (EFIAPI *WaitForEvent)(UINTN, EFI_EVENT *, UINTN *);
	VOID *SignalEvent, *CloseEvent, *CheckEvent;
	VOID *InstallProtocolInterface, *ReinstallProtocolInterface, *UninstallProtocolInterface;
	EFI_STATUS (EFIAPI *HandleProtocol)(EFI_HANDLE, EFI_GUID *, VOID **);
	VOID *Reserved, *RegisterProtocolNotify, *LocateHandle, *LocateDevicePath, *InstallConfigurationTable;
	VOID *LoadImage, *StartImage, *Exit, *UnloadImage, *ExitBootServices, *GetNextMonotonicCount;
	EFI_STATUS (EFIAPI *Stall)(UINTN);
	EFI_STATUS (EFIAPI *SetWatchdogTimer)(UINTN, UINT64, UINTN, CHAR16 *);
	VOID *ConnectController, *DisconnectController, *OpenProtocol, *CloseProtocol, *OpenProtocolInformation;
	VOID *ProtocolsPerHandle, *LocateHandleBuffer;
	EFI_STATUS (EFIAPI *LocateProtocol)(EFI_GUID *, VOID *, VOID **);
	VOID *InstallMultipleProtocolInterfaces, *UninstallMultipleProtocolInterfaces, *CalculateCrc32, *CopyMem, *SetMem;
	VOID *CreateEventEx;
} EFI_BOOT_SERVICES;

typedef struct { EFI_GUID VendorGuid; VOID *VendorTable; } EFI_CONFIGURATION_TABLE;

typedef struct {
	EFI_TABLE_HEADER Hdr;
	CHAR16 *FirmwareVendor;
	UINT32 FirmwareRevision;
	EFI_HANDLE ConsoleInHandle;
	EFI_SIMPLE_TEXT_INPUT_PROTOCOL *ConIn;
	EFI_HANDLE ConsoleOutHandle;
	EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *ConOut;
	EFI_HANDLE StandardErrorHandle;
	EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *StdErr;
	EFI_RUNTIME_SERVICES *RuntimeServices;
	EFI_BOOT_SERVICES *BootServices;
	UINTN NumberOfTableEntries;
	EFI_CONFIGURATION_TABLE *ConfigurationTable;
} EFI_SYSTEM_TABLE;

typedef struct {
	UINT32 Revision;
	EFI_HANDLE ParentHandle;
	EFI_SYSTEM_TABLE *SystemTable;
	EFI_HANDLE DeviceHandle;
	VOID *FilePath, *Reserved;
	UINT32 LoadOptionsSize;
	VOID *LoadOptions;
	VOID *ImageBase;
	UINT64 ImageSize;
	UINT32 ImageCodeType, ImageDataType;
	VOID *Unload;
} EFI_LOADED_IMAGE_PROTOCOL;

typedef struct EFI_FILE_PROTOCOL {
	UINT64 Revision;
	EFI_STATUS (EFIAPI *Open)(struct EFI_FILE_PROTOCOL *, struct EFI_FILE_PROTOCOL **, CHAR16 *, UINT64, UINT64);
	EFI_STATUS (EFIAPI *Close)(struct EFI_FILE_PROTOCOL *);
	EFI_STATUS (EFIAPI *Delete)(struct EFI_FILE_PROTOCOL *);
	EFI_STATUS (EFIAPI *Read)(struct EFI_FILE_PROTOCOL *, UINTN *, VOID *);
	EFI_STATUS (EFIAPI *Write)(struct EFI_FILE_PROTOCOL *, UINTN *, VOID *);
	VOID *GetPosition;
	EFI_STATUS (EFIAPI *SetPosition)(struct EFI_FILE_PROTOCOL *, UINT64);
	VOID *GetInfo, *SetInfo;
	EFI_STATUS (EFIAPI *Flush)(struct EFI_FILE_PROTOCOL *);
} EFI_FILE_PROTOCOL;
#define EFI_FILE_MODE_READ 0x1ULL
#define EFI_FILE_MODE_WRITE 0x2ULL
#define EFI_FILE_MODE_CREATE 0x8000000000000000ULL
#define EFI_FILE_DIRECTORY 0x10ULL

typedef struct EFI_SIMPLE_FILE_SYSTEM_PROTOCOL {
	UINT64 Revision;
	EFI_STATUS (EFIAPI *OpenVolume)(struct EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *, EFI_FILE_PROTOCOL **);
} EFI_SIMPLE_FILE_SYSTEM_PROTOCOL;

typedef struct EFI_HII_DATABASE_PROTOCOL {
	VOID *NewPackageList, *RemovePackageList, *UpdatePackageList, *ListPackageLists;
	EFI_STATUS (EFIAPI *ExportPackageLists)(struct EFI_HII_DATABASE_PROTOCOL *, EFI_HANDLE, UINTN *, VOID *);
	VOID *RegisterPackageNotify, *UnregisterPackageNotify, *FindKeyboardLayouts, *GetKeyboardLayout;
	VOID *SetKeyboardLayout, *GetPackageListHandle;
} EFI_HII_DATABASE_PROTOCOL;

#define EFI_VARIABLE_NON_VOLATILE 0x1
#define EFI_VARIABLE_BOOTSERVICE_ACCESS 0x2
#define EFI_VARIABLE_RUNTIME_ACCESS 0x4
#define EfiLoaderData 2
#define EfiResetCold 0

#endif
