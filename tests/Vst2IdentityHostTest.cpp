#include <windows.h>
#include <iostream>
#include <string>
#include "vst2_abi.h"

using namespace vst2;

namespace
{
IntPtr hostCallback (AEffect*, Int32 opcode, Int32, IntPtr, void*, float)
{
    return opcode == hostVersion ? 2400 : 0;
}

bool readString (AEffect* effect, Int32 opcode, const char* expected, const char* label)
{
    char value[64] {};
    const auto result = effect->dispatcher (effect, opcode, 0, 0, value, 0.0f);
    const std::string actual (value);
    if (result == 0 || actual != expected)
    {
        std::cerr << label << " incorreto. Esperado: '" << expected
                  << "', recebido: '" << actual << "'\n";
        return false;
    }
    std::cout << label << ": " << actual << "\n";
    return true;
}
}

int main (int argc, char** argv)
{
    if (argc != 2)
    {
        std::cerr << "Uso: MGA_Processador_VST2IdentityHostTest <caminho-da-DLL>\n";
        return 2;
    }

    const auto module = LoadLibraryA (argv[1]);
    if (module == nullptr)
    {
        std::cerr << "Nao foi possivel carregar a DLL. Erro Win32: " << GetLastError() << "\n";
        return 3;
    }

    using EntryPoint = AEffect* (*) (HostCallback);
    const auto entry = reinterpret_cast<EntryPoint> (GetProcAddress (module, "VSTPluginMain"));
    if (entry == nullptr)
    {
        std::cerr << "Export VSTPluginMain nao encontrado.\n";
        FreeLibrary (module);
        return 4;
    }

    auto* effect = entry (&hostCallback);
    if (effect == nullptr || effect->magic != kMagic || effect->dispatcher == nullptr)
    {
        std::cerr << "A DLL nao retornou uma instancia VST2 valida.\n";
        FreeLibrary (module);
        return 5;
    }

    bool ok = true;
    ok &= readString (effect, opGetEffectName, "MGA Processador", "Effect Name");
    ok &= readString (effect, opGetVendorString, "MGA", "Vendor");
    ok &= readString (effect, opGetProductString, "MGA Processador", "Product");

    constexpr Int32 expectedId = (static_cast<Int32> ('M') << 24)
                               | (static_cast<Int32> ('G') << 16)
                               | (static_cast<Int32> ('A') << 8)
                               | static_cast<Int32> ('P');
    if (effect->uniqueID != expectedId)
    {
        std::cerr << "Unique ID incorreto. Esperado MGAP, recebido 0x"
                  << std::hex << effect->uniqueID << "\n";
        ok = false;
    }
    else std::cout << "Unique ID: MGAP\n";

    effect->dispatcher (effect, opClose, 0, 0, nullptr, 0.0f);
    FreeLibrary (module);
    if (! ok) return 1;
    std::cout << "PASS: host VST2 identificou MGA Processador.\n";
    return 0;
}
