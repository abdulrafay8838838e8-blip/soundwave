// soundwave_import: loads seed/catalogue.csv into the database while the server is stopped.
// (While it is running, use Admin > Import, which runs the same code.)
#include <iostream>
#include "api/App.h"
int main() {
    try {
        sw::App app(sw::Settings::fromEnv());
        app.open();
        app.importer.tryStart();
        app.importer.run(app.store, app.search, app.model, app.settings.seedDir, [&](std::function<void()> f) {
            app.queue->submit([&] {
                f();
                return true;
            });
        });
        auto r = app.importer.report();
        std::cout << r.state << ": " << r.added << " added, " << r.duplicates.size() << " already present, "
                  << r.failed.size() << " failed of " << r.total << "\n";
        for (auto& f : r.failed)
            std::cout << "  failed: " << f << "\n";
        if (!r.error.empty()) std::cout << "  " << r.error << "\n";
        app.stop();
        return r.state == "finished" && r.failed.empty() ? 0 : 1;
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
