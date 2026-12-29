#include "app/Controller.h"

bool Controller::nvidiaHealthy() const {
    return moduleEnabled("nvidia") && nvidiaData["connected"].toBool() && nvidiaClock.isValid() &&
           nvidiaClock.elapsed() < qMax(15000, nvidiaTimer.interval() * 3);
}

void Controller::pollNvidia() {
    if (testMode || windowsSuspended || !moduleEnabled("nvidia") || nvidiaJob.isRunning())
        return;
    const auto generation = nvidiaGeneration;
    nvidiaJobGeneration = generation;
    nvidiaJob.submit([session = nvidiaSession] { return session->read(); },
                     [this, generation, started = sampleStart()](QJsonObject data) {
                         if (generation != nvidiaGeneration || !moduleEnabled("nvidia"))
                             return;
                         acceptNvidia(data, started);
                     });
}

void Controller::acceptNvidia(QJsonObject data, QElapsedTimer started) {
    if (!moduleEnabled("nvidia"))
        data = {{"connected", false}, {"status", "Disabled"}};
    if (nvidiaData["status"] != data["status"] || nvidiaData["errors"] != data["errors"])
        log("NVIDIA: " + data["status"].toString());
    nvidiaData = data;
    nvidiaClock = started;
    mergeReadings("nvidia", data["readings"].toArray());
    publish();
    emit changed();
    emit sensorsChanged();
}
