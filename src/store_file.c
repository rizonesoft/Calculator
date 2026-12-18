#include "store_file.h"
#include <impossible/file.h>
#include <impossible/text.h>

FileStatus store_file_open(StoreFile *file) {
    if (!file || file->path) return FILE_UNREADABLE;
    char *dir = NULL;
    im_result found = im_app_data_dir("Calculator", &dir);
    if (found != IM_OK) return found == IM_NO_MEMORY ? FILE_NO_MEMORY : FILE_UNREADABLE;
    im_text path = {0};
    im_add(&path, dir);
    im_free(dir);
    im_add(&path, "\\state.bin");
    if (path.failed) {
        im_text_free(&path);
        return FILE_NO_MEMORY;
    }
    *file = (StoreFile){.path = path.data};
    return FILE_OPENED;
}

void store_file_close(StoreFile *file) {
    if (!file) return;
    im_free(file->path);
    *file = (StoreFile){0};
}

static im_result begin(const StoreFile *file, im_file_lock **lock) {
    im_result result = im_file_lock_acquire(file->path, 2000, lock);
    if (result != IM_OK) return result;
    /* A held orphan cannot affect the live file or a fresh unique stage. Retry on the next lock. */
    (void)im_file_lock_clean_abandoned(*lock, NULL);
    return IM_OK;
}

static FileStatus quarantine(const char *path) {
    im_text name = {0};
    im_add(&name, path);
    im_add(&name, ".damaged");
    im_result result = name.failed ? IM_NO_MEMORY : im_move(path, name.data);
    if (result == IM_EXISTS) {
        im_add(&name, ".");
        im_add_number(&name, im_now(), 1);
        result = name.failed ? IM_NO_MEMORY : im_move(path, name.data);
    }
    im_text_free(&name);
    if (result == IM_NO_MEMORY) return FILE_NO_MEMORY;
    return result == IM_OK ? FILE_RECOVERED : FILE_QUARANTINE_FAILED;
}

static FileStatus read_state(const char *path, Store **out, bool recover) {
    char *bytes = NULL;
    size_t length = 0;
    im_result read = im_read(path, STORE_MAX, &bytes, &length);
    if (read == IM_MISSING) return FILE_FIRST_USE;
    if (read == IM_TOO_LARGE) return FILE_INCOMPATIBLE;
    if (read == IM_NO_MEMORY) return FILE_NO_MEMORY;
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
        return quarantine(path);
    }
    return FILE_UNREADABLE;
}

FileStatus store_file_load(StoreFile *file, Store **out) {
    if (!file) return FILE_UNREADABLE;
    file->loaded = false;
    if (!file->path || !*file->path || !out) return FILE_UNREADABLE;
    /* Reserve the clean state before moving anything. */
    Store *clean = store_new();
    if (!clean) return FILE_NO_MEMORY;
    Store *decoded = NULL;
    im_file_lock *lock = NULL;
    im_result started = begin(file, &lock);
    if (started != IM_OK) {
        store_free(clean);
        return started == IM_NO_MEMORY ? FILE_NO_MEMORY : FILE_UNREADABLE;
    }
    FileStatus result = read_state(im_file_lock_path(lock), &decoded, true);
    im_file_lock_release(lock);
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

static FileStatus save_locked(im_file_lock *lock, StoreFile *file, const Store *state) {
    Store *current = NULL;
    FileStatus read = read_state(im_file_lock_path(lock), &current, false);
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
    im_result written = im_file_lock_write(lock, data, length, read == FILE_LOADED);
    calc_free(data);
    if (written == IM_NO_MEMORY) return FILE_NO_MEMORY;
    return written == IM_OK ? FILE_SAVED : FILE_SAVE_FAILED;
}

FileStatus store_file_save(StoreFile *file, const Store *state) {
    if (!file || !file->loaded || !state) return FILE_RELOAD_REQUIRED;
    im_file_lock *lock = NULL;
    im_result started = begin(file, &lock);
    if (started != IM_OK) return started == IM_NO_MEMORY ? FILE_NO_MEMORY : FILE_SAVE_FAILED;
    FileStatus result = save_locked(lock, file, state);
    im_file_lock_release(lock);
    return result;
}
