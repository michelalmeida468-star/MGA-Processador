#include <iostream>
#include <string>
#include <juce_audio_processors/juce_audio_processors.h>

int main (int argc, char** argv)
{
    if (argc != 2)
    {
        std::cerr << "Uso: MGA_Processador_VST3IdentityHostTest <caminho-do-bundle-vst3>\n";
        return 2;
    }

    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> descriptions;
    format.findAllTypesForFile (descriptions, juce::File (juce::String::fromUTF8 (argv[1])).getFullPathName());

    if (descriptions.isEmpty())
    {
        std::cerr << "O host JUCE nao encontrou nenhuma classe VST3 no bundle.\n";
        return 3;
    }

    bool foundExpected = false;
    for (const auto* description : descriptions)
    {
        std::cout << "Nome: " << description->name << "\n"
                  << "Fabricante: " << description->manufacturerName << "\n"
                  << "Formato: " << description->pluginFormatName << "\n"
                  << "Identificador: " << description->fileOrIdentifier << "\n";

        if (description->name == "MGA Processador"
            && description->manufacturerName == "MGA"
            && description->pluginFormatName == "VST3")
            foundExpected = true;
    }

    if (! foundExpected)
    {
        std::cerr << "FAIL: o host nao identificou o plugin como MGA Processador / MGA / VST3.\n";
        return 1;
    }

    std::cout << "PASS: host VST3 identificou MGA Processador.\n";
    return 0;
}
