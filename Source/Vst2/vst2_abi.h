// Declaracao minima e independente da ABI de plugins VST 2.x (layout de AEffect + opcodes).
// Escrita do zero para este projeto; nao inclui nem deriva do SDK da Steinberg.
// "VST" e marca registrada da Steinberg Media Technologies GmbH.
#pragma once
#include <cstdint>

namespace vst2
{
using Int32 = std::int32_t;
using IntPtr = std::intptr_t;

struct AEffect;
using HostCallback = IntPtr (*) (AEffect*, Int32 opcode, Int32 index, IntPtr value, void* ptr, float opt);
using DispatcherProc = IntPtr (*) (AEffect*, Int32 opcode, Int32 index, IntPtr value, void* ptr, float opt);
using ProcessProc = void (*) (AEffect*, float** inputs, float** outputs, Int32 frames);
using ProcessDoubleProc = void (*) (AEffect*, double** inputs, double** outputs, Int32 frames);
using SetParamProc = void (*) (AEffect*, Int32 index, float value);
using GetParamProc = float (*) (AEffect*, Int32 index);

struct AEffect
{
    Int32 magic;                     // 'VstP'
    DispatcherProc dispatcher;
    ProcessProc process;             // legado (acumulativo)
    SetParamProc setParameter;
    GetParamProc getParameter;
    Int32 numPrograms, numParams, numInputs, numOutputs, flags;
    IntPtr resvd1, resvd2;
    Int32 initialDelay, realQualities, offQualities;
    float ioRatio;
    void* object;
    void* user;
    Int32 uniqueID, version;
    ProcessProc processReplacing;
    ProcessDoubleProc processDoubleReplacing;
    char future[56];
};

constexpr Int32 kMagic = 0x56737450;            // "VstP"
constexpr Int32 kFlagHasEditor = 1 << 0;
constexpr Int32 kFlagCanReplacing = 1 << 4;

struct ERect { std::int16_t top, left, bottom, right; };

// opcodes do host -> plugin
enum : Int32
{
    opOpen = 0, opClose = 1, opSetProgram = 2, opGetProgram = 3, opSetProgramName = 4, opGetProgramName = 5,
    opGetParamLabel = 6, opGetParamDisplay = 7, opGetParamName = 8, opSetSampleRate = 10, opSetBlockSize = 11,
    opMainsChanged = 12, opEditGetRect = 13, opEditOpen = 14, opEditClose = 15, opEditIdle = 19, opCanBeAutomated = 26, opGetProgramNameIndexed = 29,
    opGetPlugCategory = 35, opGetEffectName = 45, opGetVendorString = 47, opGetProductString = 48,
    opGetVendorVersion = 49, opCanDo = 51, opGetTailSize = 52, opGetVstVersion = 58
};
// opcodes plugin -> host
enum : Int32 { hostAutomate = 0, hostVersion = 1, hostIOChanged = 13, hostUpdateDisplay = 42, hostBeginEdit = 43, hostEndEdit = 44 };

constexpr Int32 kCategoryEffect = 1;
constexpr Int32 kVstVersion = 2400;
} // namespace vst2
