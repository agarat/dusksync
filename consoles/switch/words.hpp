// What the mod says.
#pragma once

namespace dusksync {

struct Words {
    const char *syncing, *same, *uploaded, *downloaded, *restart, *newer, *nothing, *conflict, *offline, *unreadable, *unusable, *unknown,
        *unauthorized, *region, *notSave, *empty, *server, *button;
};

inline constexpr Words kEnglish{
    .syncing = "Syncing...",
    .same = "The save is up to date.",
    .uploaded = "Save uploaded.",
    .downloaded = "New save downloaded.",
    .restart = "New save downloaded. Close and open the game before playing.",
    .newer = "There is a newer save. Go back to Dusklight's menu without saving to use it.",
    .nothing = "There are no saves yet.",
    .conflict = "This save and the one on the server changed separately. Choose which one to use on the server's page, then sync again.",
    .offline = "The server cannot be reached. It will try again by itself.",
    .unreadable = "The save could not be read: ",
    .unusable = "The downloaded save could not be used: ",
    .unknown = "That address does not answer like Dusksync.",
    .unauthorized = "The server does not accept the key in config.ini.",
    .region = "The save is from another region than the server's.",
    .notSave = "The server does not recognize the save as one from Twilight Princess.",
    .empty = "The save is empty or damaged, so it was not uploaded.",
    .server = "The server could not do it.",
    .button = "Sync now",
};

inline constexpr Words kSpanish{
    .syncing = "Sincronizando...",
    .same = "La partida ya está al día.",
    .uploaded = "Partida subida.",
    .downloaded = "Partida nueva descargada.",
    .restart = "Partida nueva descargada. Cierra y abre el juego antes de jugar.",
    .newer = "Hay una partida más nueva. Vuelve al menú de Dusklight sin guardar para usarla.",
    .nothing = "Todavía no hay ninguna partida.",
    .conflict = "Esta partida y la del servidor cambiaron por separado. Elige cuál usar en la página del servidor y vuelve a sincronizar.",
    .offline = "Sin conexión con el servidor. Se reintentará solo.",
    .unreadable = "No se pudo leer la partida: ",
    .unusable = "No se pudo usar la partida descargada: ",
    .unknown = "Esa dirección no responde como Dusksync.",
    .unauthorized = "El servidor no acepta la clave de config.ini.",
    .region = "La partida es de otra región que la del servidor.",
    .notSave = "El servidor no reconoce la partida como una de Twilight Princess.",
    .empty = "La partida está vacía o dañada, así que no se subió.",
    .server = "El servidor no pudo hacerlo.",
    .button = "Sincronizar ahora",
};

}  // namespace dusksync
