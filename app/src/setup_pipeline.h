// SPDX-License-Identifier: GPL-3.0-or-later
// The whole "files -> playable game" sequence as one blocking call: check the inputs, install them into the data layout, export the C,
// compile the modules, verify a headless boot, stamp the modules. The Setup page runs it on a worker thread; kartrecomp-setup runs it from
// a shell (acceptance runs, support).
#pragma once

#include <QString>
#include <atomic>
#include <functional>

#include "setup_paths.h"
#include "setup_validate.h"

struct PipelineResult {
    bool ok = false;
    QString message; // why it failed, or "" when ok
};

/// Free space the pipeline insists on (bytes). Tests set both to 0.
struct PipelineLimits {
    qint64 cacheBytes = 6LL << 30; // work files of the build (measured 4.9 GB at the peak on 4.0.1, a little more on 3.0.4)
    qint64 dataBytes = 2LL << 30;  // the finished game and the installed files
};

/// Bytes Setup has to copy, not just rename, into the data folder: a game file that lives on another disk than the data folder is
/// copied there (and the original removed), so its size must be free there on top of what the build writes. 0 when everything is
/// on the same disk, already in place, or `inputs` is decrypted files.
qint64 BytesCopiedAcrossDisks(const SetupInputs& inputs, const DataLayout& layout);

/// `progress(permille, text)`: 0..1000 over validate (0-10), export (10-100), compile (100-950), verify (950-990), shader
/// preparation when data/mk8d-<version>/pipelines.txt exists (990-999), stamp (1000).
PipelineResult RunSetupPipeline(const SetupInputs& inputs, const DataLayout& layout, const BuilderPaths& paths,
                                const std::function<void(int, const QString&)>& progress, const std::atomic<bool>* cancel,
                                const PipelineLimits& limits = {});
