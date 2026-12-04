#include <windows.h>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#include <wrl/client.h>

#include "wasapi/loopback.h"

#include <cstdio>
#include <cwchar>
#include <fcntl.h>
#include <io.h>
#include <memory>

using Microsoft::WRL::ComPtr;
using EndpointId = std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)>;

static void check(HRESULT result, const wchar_t* operation) {
    if (FAILED(result)) {
        std::fwprintf(stderr, L"%ls failed (0x%08lX).\n", operation,
                      static_cast<unsigned long>(result));
        throw result;
    }
}

static EndpointId endpoint_id(IMMDevice& device) {
    LPWSTR id = nullptr;
    check(device.GetId(&id), L"Get audio output ID");
    return EndpointId(id, CoTaskMemFree);
}

static void list_outputs(IMMDeviceEnumerator& enumerator) {
    ComPtr<IMMDeviceCollection> outputs;
    check(enumerator.EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, outputs.GetAddressOf()),
          L"Enumerate active audio outputs");

    UINT count = 0;
    check(outputs->GetCount(&count), L"Count audio outputs");
    if (count == 0) {
        std::wprintf(L"No active audio outputs found.\n");
    }

    for (UINT i = 0; i < count; ++i) {
        ComPtr<IMMDevice> output;
        check(outputs->Item(i, output.GetAddressOf()), L"Get audio output");

        const auto id = endpoint_id(*output.Get());

        ComPtr<IPropertyStore> properties;
        PROPVARIANT name{};
        const wchar_t* label = L"(name unavailable)";
        if (SUCCEEDED(output->OpenPropertyStore(STGM_READ, properties.GetAddressOf())) &&
            SUCCEEDED(properties->GetValue(PKEY_Device_FriendlyName, &name)) &&
            name.vt == VT_LPWSTR && name.pwszVal && *name.pwszVal) {
            label = name.pwszVal;
        }
        std::wprintf(L"%u. %ls\n   %ls\n", i + 1, label, id.get());
        PropVariantClear(&name);
    }
}

int wmain(int argc, wchar_t* argv[]) {
    const bool capture = (argc == 2 || argc == 3) && std::wcscmp(argv[1], L"--capture") == 0;
    const bool measure = argc == 4 && std::wcscmp(argv[1], L"--measure") == 0;
    const bool mirror = measure || (argc == 4 && std::wcscmp(argv[1], L"--mirror") == 0);
    if (argc != 1 && !capture && !mirror) {
        std::fwprintf(stderr, L"Usage: audioflow [--capture [output-id] | --mirror source-id destination-id\n"
                              L"                  | --measure source-id destination-id]\n");
        return 1;
    }

    if (_setmode(_fileno(stdout), _O_U8TEXT) == -1) {
        std::fwprintf(stderr, L"Could not set console output encoding.\n");
        return 1;
    }

    try {
        check(CoInitializeEx(nullptr, COINIT_MULTITHREADED), L"Initialize COM");
    } catch (HRESULT) {
        return 1;
    }

    int exit_code = 0;
    try {
        ComPtr<IMMDeviceEnumerator> enumerator;
        check(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                               IID_PPV_ARGS(enumerator.GetAddressOf())),
              L"Create audio device enumerator");

        if (argc == 1) {
            list_outputs(*enumerator.Get());
        } else {
            ComPtr<IMMDevice> output;
            const auto result = argc >= 3
                ? enumerator->GetDevice(argv[2], output.GetAddressOf())
                : enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, output.GetAddressOf());
            check(result, L"Find loopback output");
            ComPtr<IMMDevice> destination;
            if (mirror) {
                check(enumerator->GetDevice(argv[3], destination.GetAddressOf()), L"Find playback output");
                const auto source_id = endpoint_id(*output.Get());
                const auto destination_id = endpoint_id(*destination.Get());
                if (_wcsicmp(source_id.get(), destination_id.get()) == 0) {
                    check(E_INVALIDARG, L"Source and destination must be different outputs");
                }
            }
            check(capture_loopback(*output.Get(), destination.Get(), measure),
                  measure ? L"Measure WASAPI outputs" :
                  mirror ? L"Mirror WASAPI loopback" : L"Capture WASAPI loopback");
        }
    } catch (HRESULT) {
        exit_code = 1;
    }
    CoUninitialize();
    return exit_code;
}
