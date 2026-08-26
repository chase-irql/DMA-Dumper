#pragma once

#include "Platform.h"

#include <memory>

namespace dma_dumper {

class DmaWorker;

class Ui final {
public:
    Ui(DmaWorker& worker, RuntimeFiles runtimeFiles);
    ~Ui();

    Ui(const Ui&) = delete;
    Ui& operator=(const Ui&) = delete;
    Ui(Ui&&) = delete;
    Ui& operator=(Ui&&) = delete;

    void Start();
    void Render(Platform& platform);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace dma_dumper
