// Dusksync for Dusklight, Alek's edition: connects sync.cpp to the game.
#include "src/platform_io.hpp"
#include "src/sdk_adapters.hpp"
#include "clock.hpp"
#include "http.h"
#include "sync.hpp"

#include <mods/service.hpp>
#include <mods/svc/hook.hpp>
#include <mods/svc/host.h>
#include <mods/svc/http.h>
#include <mods/svc/log.h>
#include <mods/svc/save.h>
#include <mods/svc/save_snapshot.h>
#include <mods/svc/ui.h>

#include <atomic>
#include <cstring>
#include <memory>
#include <pthread.h>
#include <strings.h>

DEFINE_MOD();
IMPORT_OPTIONAL_SERVICE_VERSION(HookService, svc_hook, 0);
IMPORT_SERVICE_VERSION(HostService, svc_host, 2);
IMPORT_SERVICE_VERSION(LogService, svc_log, 0);
IMPORT_SERVICE_VERSION(UiService, svc_ui, 0);
IMPORT_SERVICE_VERSION(SaveService, svc_save, 0);
IMPORT_SERVICE_VERSION(HttpService, svc_http, 0);
IMPORT_SERVICE_VERSION(SaveSnapshotService, svc_save_snapshot, 0);

DEFINE_HOOK_SYMBOL("OSTicksToCalendarTime", void(int64_t, dusksync::Date*), ShowDate);

namespace {

namespace io = crosssave::io;
using dusksync::Reply;
using Done = std::function<void(Reply)>;

// The game's own HTTP service only accepts https. A server inside the home network is reached from a thread.
struct LocalRequest {
    pthread_t thread{};
    crosssave::Bytes body;
    std::string base;
    Done done;
    Reply reply;
    std::atomic<bool> finished{false};
};

struct State {
    config settings{};
    url server{};
    std::string address, authorization;
    std::unique_ptr<crosssave::sdk::SnapshotLocalStore> local;
    std::unique_ptr<dusksync::Sync> sync;
    std::unique_ptr<LocalRequest> request;
    const dusksync::Words* words = &dusksync::kEnglish;
    UiElementHandle text = 0;
};
State* g = nullptr;
std::atomic<bool> leaving{false};

void notify(const std::string& message) {
    svc_log->write(mod_ctx, LOG_LEVEL_INFO, message.c_str());
    std::string body;
    for (const char c : message) body += c == '<' ? "&lt;" : c == '&' ? "&amp;" : std::string(1, c);
    UiToastDesc toast = UI_TOAST_DESC_INIT;
    toast.title_rml = "Dusksync";
    toast.body_rml = body.c_str();
    svc_ui->push_toast(mod_ctx, &toast);
}

void complete(ModContext*, HttpRequestHandle, const HttpResult* result, void* data) {
    const std::unique_ptr<Done> done{static_cast<Done*>(data)};
    Reply reply;
    reply.ok = result->error == HTTP_ERROR_NONE;
    reply.status = result->status_code;
    if (!reply.ok && result->error_message) svc_log->write(mod_ctx, LOG_LEVEL_WARN, result->error_message);
    for (uint32_t i = 0; i < result->header_count; ++i) {
        const auto& header = result->headers[i];
        if (!strcasecmp(header.name, "X-Dusksync-Action")) reply.action = header.value;
        if (!strcasecmp(header.name, "X-Dusksync-Version")) reply.version = header.value;
        if (!strcasecmp(header.name, "X-Dusksync-Error")) reply.error = header.value;
    }
    const auto* body = static_cast<const uint8_t*>(result->body);
    if (body) reply.body.assign(body, body + result->body_size);
    (*done)(std::move(reply));
}

void* run_local(void* data) {
    auto& request = *static_cast<LocalRequest*>(data);
    sync_reply raw{};
    enum text why;
    if (http_post(&g->server, "/sync/v1/save", g->settings.key, request.body.data(), request.body.size(), request.base.c_str(), &raw, &why) &&
        sync_parse(&raw)) {
        request.reply.ok = true;
        request.reply.status = raw.status;
        request.reply.action = raw.action;
        request.reply.version = raw.version;
        request.reply.error = raw.error;
        request.reply.body.assign(raw.body, raw.body + raw.len);
    }
    free(raw.raw);
    request.finished = true;
    return nullptr;
}

void send(crosssave::Bytes gci, std::string base, Done done) {
    if (!g->server.tls) {
        g->request = std::make_unique<LocalRequest>();
        g->request->body = std::move(gci);
        g->request->base = std::move(base);
        g->request->done = std::move(done);
        if (pthread_create(&g->request->thread, nullptr, run_local, g->request.get()) == 0) return;
        const auto failed = std::move(g->request);
        return failed->done({});
    }
    const HttpHeader headers[] = {{"Authorization", g->authorization.c_str()}, {"X-Dusksync-Base", base.c_str()},
        {"Content-Type", "application/octet-stream"}};
    HttpRequestDesc request = HTTP_REQUEST_DESC_INIT;
    request.method = HTTP_METHOD_POST;
    request.url = g->address.c_str();
    request.headers = headers;
    request.header_count = 3;
    request.body = gci.data();
    request.body_size = gci.size();
    request.total_timeout_ms = 60000;
    auto pending = std::make_unique<Done>(std::move(done));
    HttpRequestHandle handle = 0;
    if (svc_http->request(mod_ctx, &request, complete, pending.get(), &handle) == MOD_OK) {
        pending.release();  // complete() frees it
        return;
    }
    (*pending)({});
}

void on_date(ModContext*, void* args, void*, void*) {
    dusksync::to_local(mods::arg<int64_t>(args, 0), *mods::arg<dusksync::Date*>(args, 1));
}
void on_saved(ModContext*, uint32_t, void*) { g->sync->saved(io::monotonic_ms()); }
void on_button(ModContext*, void*) { g->sync->now(); }

ModResult build_panel(ModContext*, UiElementHandle panel, void*, ModError*) {
    svc_ui->pane_add_text(mod_ctx, panel, "", &g->text);
    UiControlDesc button = UI_CONTROL_DESC_INIT;
    button.kind = UI_CONTROL_BUTTON;
    button.label = g->words->button;
    button.on_pressed = on_button;
    svc_ui->pane_add_control(mod_ctx, panel, &button, nullptr);
    return MOD_OK;
}

ModResult update_panel(ModContext*, void*, ModError*) {
    svc_ui->elem_set_text(mod_ctx, g->text, g->sync->message().c_str());
    return MOD_OK;
}

}  // namespace

MOD_EXPORT ModResult mod_initialize(ModError* error) {
    const char* folder = nullptr;
    if (svc_host->data_dir(mod_ctx, &folder) != MOD_OK || !folder)
        return mods::set_error(error, MOD_UNAVAILABLE, "Dusksync has no data folder.");
    auto state = std::make_unique<State>();
    const int line = config_read(io::join(folder, "config.ini").c_str(), &state->settings);
    if (line) {
        const std::string problem = line < 0 ? "Dusksync: config.ini is missing in mod_data/io.github.agarat.dusksync, or lacks server or key."
                                             : "Dusksync: config.ini has a mistake on line " + std::to_string(line) + ".";
        return mods::set_error(error, MOD_UNAVAILABLE, problem.c_str());
    }
    url_parse(state->settings.server, &state->server);
    state->address = "https://" + std::string(state->server.host) + ":" + std::to_string(state->server.port) + "/sync/v1/save";
    state->authorization = "Bearer " + std::string(state->settings.key);
    if (!strcmp(state->settings.language, "es")) state->words = &dusksync::kSpanish;
    state->local = std::make_unique<crosssave::sdk::SnapshotLocalStore>(folder);
    state->sync = std::make_unique<dusksync::Sync>(*state->local, *state->words, send, notify);
    g = state.release();
    leaving = false;
    http_cancelled = [] { return leaving.load(); };
    g->sync->now();
    svc_save->observe_saves(mod_ctx, nullptr, nullptr, on_saved, nullptr, nullptr);
    if (mods::hook::add_post<ShowDate>(on_date) != MOD_OK) svc_log->write(mod_ctx, LOG_LEVEL_WARN, "The game will show dates in UTC.");
    UiModsPanelDesc panel = UI_MODS_PANEL_DESC_INIT;
    panel.build = build_panel;
    panel.update = update_panel;
    svc_ui->register_mods_panel(mod_ctx, &panel);
    return MOD_OK;
}

MOD_EXPORT ModResult mod_update(ModError*) {
    if (g->request && g->request->finished) {
        const auto request = std::move(g->request);
        pthread_join(request->thread, nullptr);
        request->done(std::move(request->reply));
    }
    g->sync->tick(io::monotonic_ms());
    return MOD_OK;
}

MOD_EXPORT ModResult mod_shutdown(ModError*) {
    if (!g) return MOD_OK;
    leaving = true;
    if (g->request) pthread_join(g->request->thread, nullptr);
    delete g;
    g = nullptr;
    return MOD_OK;
}
