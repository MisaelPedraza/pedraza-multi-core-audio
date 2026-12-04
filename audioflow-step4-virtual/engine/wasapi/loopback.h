#pragma once

#include <windows.h>
#include <mmdeviceapi.h>

HRESULT capture_loopback(IMMDevice& output, IMMDevice* destination, bool measure);
