#include "Neural/NeuralEngine.h"

#include <algorithm>
#include <cctype>
#include <cstdio>

#ifdef MELODIFY_NEURAL
#include "Neural/BasicPitchEngine.h"
#include "Neural/DemucsEngine.h"
#include "Neural/KeyModelEngine.h"
#endif

namespace Melodify
{

bool neuralEngineAvailable()
{
#ifdef MELODIFY_NEURAL
    return true;
#else
    return false;
#endif
}

std::unique_ptr<NeuralEngine> createNeuralEngine(const std::string& name)
{
    std::string n = name;
    std::transform(n.begin(), n.end(), n.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

#ifndef MELODIFY_NEURAL
    (void) n;
    std::fprintf(stderr,
                 "melodify: neural engine not compiled in. Rebuild with "
                 "-DMELODIFY_NEURAL=ON and ONNX Runtime.\n");
    return nullptr;
#else
    if (n.empty() || n == "basic-pitch" || n == "basicpitch" || n == "basic_pitch")
        return std::make_unique<BasicPitchEngine>();

    if (n == "piano")
        return std::make_unique<KeyModelEngine>("piano");
    if (n == "guitar")
        return std::make_unique<KeyModelEngine>("guitar");
    if (n == "demucs")
        return std::make_unique<DemucsEngine>();

    std::fprintf(stderr, "melodify: unknown neural engine '%s'\n", name.c_str());
    return nullptr;
#endif
}

} // namespace Melodify
