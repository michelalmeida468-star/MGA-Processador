// Interface nativa (Win32/GDI) do VST2: adaptador que desenha a interface comum (TrioUi) com GDI. Sem dependencias externas.
#pragma once
#include "../TrioUi.h"

namespace gui
{
bool available();                                  // true apenas no Windows
int width();
int height();
void* open (opx::UiHost* host, void* parentHwnd);  // devolve um handle (ou nullptr)
void close (void* handle);
}
