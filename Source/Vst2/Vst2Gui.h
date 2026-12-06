// Interface grafica nativa (Win32/GDI) para o plugin VST2. Sem dependencias externas.
#pragma once
#include "../ParamTable.h"

namespace gui
{
struct Host
{
    virtual ~Host() = default;
    virtual float get (int paramIndex) = 0;                // valor real do parametro
    virtual void set (int paramIndex, float value) = 0;    // valor real; notifica o host (automacao)
    virtual int program() = 0;
    virtual void setProgram (int index) = 0;
    virtual const opx::Meters& meters() = 0;
    virtual const opx::ChangeTracker& changes() = 0;       // destaque do que a ultima predefinicao mudou
    virtual const opx::Analyzer& analyzer() = 0;
    virtual double sampleRate() = 0;
    virtual int currentPage() = 0;
    virtual void setPage (int) = 0;
};

bool available();                         // true apenas no Windows
int width();
int height();
void* open (Host* host, void* parentHwnd);
void close (void* handle);
}
