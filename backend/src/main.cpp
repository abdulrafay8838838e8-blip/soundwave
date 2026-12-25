// soundwave_server: the Tier 2 process. Configuration comes from environment variables.
#include <csignal>
#include <iostream>
#include "api/App.h"

static httplib::Server* running = nullptr;
static void onSignal(int) {
    if (running) running->stop();
}

int main() {
    try {
        sw::App app(sw::Settings::fromEnv());
        app.open();
        httplib::Server srv;
        app.routes(srv);
        running = &srv;
        std::signal(SIGINT, onSignal);
        std::signal(SIGTERM, onSignal);
        std::signal(SIGPIPE, SIG_IGN);
        if (app.settings.origin.empty())
            app.store.log("SOUNDWAVE_FRONTEND_ORIGIN is not set, so browsers on other addresses will be refused");
        int waiting = 0;
        for (auto& d : sw::dsaTable())
            waiting += d.state() != sw::DsaState::Student && d.number;
        app.store.log("ready on port " + std::to_string(app.settings.port) + " in " +
                      std::to_string(int(app.store.recovery.ms)) + " ms; " + std::to_string(waiting) +
                      " of 15 student structures still to write");
        if (!srv.listen(app.settings.host, app.settings.port)) {
            std::cerr << "could not listen on port " << app.settings.port << "\n";
            return 1;
        }
        app.store.log("stopping: finishing queued changes");
        running = nullptr;
        app.stop();
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "SOUNDWAVE could not start: " << e.what() << "\n";
        return 1;
    }
}
