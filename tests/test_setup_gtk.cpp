// Run on a test display (xvfb-run). All events target this process.
#include "../src/setup/gtk_window.cpp"
#include <chrono>
#include <iostream>
#include <thread>

using namespace bb::setup;
using namespace bb::setup::ui;

static void expect(bool ok, const char* problem) {
    if (!ok) throw std::runtime_error(problem);
}

static void waitFor(Launcher& model, int percent = 100) {
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    while (model.busy() && model.progress.load() < percent) {
        expect(std::chrono::steady_clock::now() < deadline,"Setup timed out");
        g_main_context_iteration(nullptr,FALSE);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
}

int main(int argc, char** argv) {
    try {
        if (argc != 2 && argc != 3) throw std::runtime_error("Expected NEW_ROOT [ORIGINAL]");
        expect(gtk_init_check(nullptr,nullptr),"No display. Use xvfb-run.");
        fs::path root(argv[1]);
        expect(!fs::exists(root),"Use a fresh directory");
        Launcher model;
        model.root = root;
        Window window(model);
        gtk_widget_show_all(window.window);
        auto click = [&](Control id) { gtk_button_clicked(GTK_BUTTON(window.controls[id])); };
        click(Play);
        expect(!model.error.empty() && !model.busy(),"Empty path accepted");
        window.source((root/"missing.zip").c_str());
        expect(model.options.picture && model.options.sound,"Fresh setup must offer both HD packs by default");
        click(Sound);
        expect(model.options.picture && !model.options.sound,"Sound can be disabled independently");
        click(Picture);
        expect(!model.options.picture && !model.options.sound,"Original presentation remains available");
        click(Sound);
        expect(!model.options.picture && model.options.sound,"Picture can be disabled independently");
        click(Picture);
        expect(model.options.picture && model.options.sound,"Both packs can be restored");
        click(Play);
        waitFor(model);
        expect(!model.accepted && !model.error.empty() && !fs::exists(root),"Invalid game installed");
        expect(gtk_widget_get_sensitive(window.controls[Source]),"Cannot edit after an error");
        if (argc == 3) {
            Launcher interrupted;
            interrupted.root = root;
            interrupted.options = {true, true};
            Window other(interrupted);
            other.source(argv[2]);
            gtk_button_clicked(GTK_BUTTON(other.controls[Play]));
            waitFor(interrupted,30);
            expect(gtk_widget_get_sensitive(other.controls[Cancel]),"Cannot cancel");
            gtk_button_clicked(GTK_BUTTON(other.controls[Cancel]));
            waitFor(interrupted);
            expect(interrupted.cancelled() && !interrupted.accepted && fs::is_empty(root),
                   "Cancel did not roll back");
            window.source(argv[2]);
            gtk_widget_activate(window.controls[Source]);
            waitFor(model);
            if (!model.accepted) throw std::runtime_error(model.error);
            auto installed = readInstallation(root);
            expect(installed.enabled.picture && installed.enabled.sound,"Settings lost");
        } else {
            click(Cancel);
            expect(!model.accepted && !fs::exists(root),"Cancel modified home");
        }
        std::cout << "GTK setup checks passed.\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
