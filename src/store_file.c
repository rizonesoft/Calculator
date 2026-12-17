#include "store_file.h"
#include <impossible/file.h>
#include <impossible/text.h>

static bool quarantine(const char *path) {
    im_text name = {0};
    im_add(&name, path);
    im_add(&name, ".damaged");
    im_result result = name.failed ? IM_FAILED : im_move(path, name.data);
    if (result == IM_EXISTS) {
        im_add(&name, ".");
        im_add_number(&name, im_now(), 1);
        result = name.failed ? IM_FAILED : im_move(path, name.data);
    }
    im_text_free(&name);
    return result == IM_OK;
}

static FileStatus read_state(const char *path, Store **out, bool recover) {
    char *bytes = NULL;
    size_t length = 0;
    im_result read = im_read(path, STORE_MAX, &bytes, &length);
    if (read == IM_MISSING) return FILE_FIRST_USE;
    if (read == IM_TOO_LARGE) return FILE_INCOMPATIBLE;
    if (read != IM_OK) return FILE_UNREADABLE;
    StoreResult result = store_decode((const uint8_t *)bytes, length, out);
    im_free(bytes);
    switch (result) {
    case STORE_OK:
        return FILE_LOADED;
    case STORE_MEMORY:
        return FILE_NO_MEMORY;
    case STORE_NEWER:
    case STORE_LIMIT:
        return FILE_INCOMPATIBLE;
    case STORE_DAMAGED:
        if (!recover) return FILE_RELOAD_REQUIRED;
        return quarantine(path) ? FILE_RECOVERED : FILE_QUARANTINE_FAILED;
    }
    return FILE_UNREADABLE;
}

FileStatus store_load_locked(StoreFile *file, Store **out) {
    if (!file) return FILE_UNREADABLE;
    file->loaded = false;
    if (!file->path || !*file->path || !out) return FILE_UNREADABLE;
    /* Reserve the clean state before moving anything. */
    Store *clean = store_new();
    if (!clean) return FILE_NO_MEMORY;
    Store *decoded = NULL;
    FileStatus result = read_state(file->path, &decoded, true);
    if (result == FILE_FIRST_USE || result == FILE_RECOVERED)
        decoded = clean;
    else
        store_free(clean);
    if (decoded) {
        *out = decoded;
        file->loaded = true;
    }
    return result;
}

FileStatus store_save_locked(StoreFile *file, const Store *state) {
    if (!file || !file->loaded || !state) return FILE_RELOAD_REQUIRED;
    Store *current = NULL;
    FileStatus read = read_state(file->path, &current, false);
    if (read != FILE_LOADED && read != FILE_FIRST_USE) {
        file->loaded = false;
        return read;
    }
    /* Another compatible writer may have installed newer extension bytes. */
    Store snapshot = *state;
    if (current) {
        snapshot.extensions = current->extensions;
        snapshot.extension_size = current->extension_size;
    }
    uint8_t *data = NULL;
    size_t length = 0;
    StoreResult encoded = store_encode(&snapshot, &data, &length);
    store_free(current);
    if (encoded != STORE_OK) return encoded == STORE_MEMORY ? FILE_NO_MEMORY : FILE_SAVE_FAILED;
    im_text unique = {0};
    im_add_number(&unique, im_now(), 1);
    im_result written =
        unique.failed ? IM_FAILED : im_write(file->path, data, length, read == FILE_LOADED, unique.data);
    im_text_free(&unique);
    calc_free(data);
    return written == IM_OK ? FILE_SAVED : FILE_SAVE_FAILED;
}
