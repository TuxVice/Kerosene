/**
 * hidsdi.h for kerosene on linux: no hid devices are opened (pengvin hands every pad to vicehook), so these fail
 */
#pragma once

#include <windows.h>

typedef void* PHIDP_PREPARSED_DATA;
#define HIDP_STATUS_SUCCESS (static_cast<NTSTATUS>(0x00110000))

typedef struct _HIDD_ATTRIBUTES {
    ULONG Size;
    USHORT VendorID, ProductID, VersionNumber;
} HIDD_ATTRIBUTES, *PHIDD_ATTRIBUTES;

typedef struct _HIDP_CAPS {
    USHORT Usage, UsagePage, InputReportByteLength, OutputReportByteLength, FeatureReportByteLength;
    USHORT Reserved[17];
    USHORT NumberLinkCollectionNodes, NumberInputButtonCaps, NumberInputValueCaps, NumberInputDataIndices,
        NumberOutputButtonCaps, NumberOutputValueCaps, NumberOutputDataIndices, NumberFeatureButtonCaps,
        NumberFeatureValueCaps, NumberFeatureDataIndices;
} HIDP_CAPS, *PHIDP_CAPS;

// unsupported.cpp
void HidD_GetHidGuid(GUID* out);
BOOLEAN HidD_GetAttributes(HANDLE device, PHIDD_ATTRIBUTES out);
BOOLEAN HidD_GetPreparsedData(HANDLE device, PHIDP_PREPARSED_DATA* out);
BOOLEAN HidD_FreePreparsedData(PHIDP_PREPARSED_DATA data);
NTSTATUS HidP_GetCaps(PHIDP_PREPARSED_DATA data, PHIDP_CAPS out);
