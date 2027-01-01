#pragma once
#include <pch.h>

class ToneLabRender final : public ConsoleApplication::Command
{
public:
    ToneLabRender();
private:
    static void render (const ArgumentList& args);
};
