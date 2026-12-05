#ifndef WEB2PSP_STORAGE_H
#define WEB2PSP_STORAGE_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
#define STORAGE_KEY_MAX 64
#define STORAGE_VALUE_MAX 1024
#define STORAGE_ENTRY_MAX 128
#define STORAGE_FILE_MAX 131072
typedef enum { STORAGE_OK=0, STORAGE_NOT_FOUND=1, STORAGE_ERR_ARGUMENT=-1, STORAGE_ERR_IO=-2, STORAGE_ERR_LIMIT=-3, STORAGE_ERR_FORMAT=-4 } StorageResult;
/* Set a trusted build-generated identifier before storage_init(). */
StorageResult storage_set_project_id(const char *stable_id);
/* Loads this project's versioned JSON database and attempts backup recovery. */
StorageResult storage_init(void);
/* Native byte/string operations. Keys/values are UTF-8 C strings for JSON files. */
StorageResult storage_get(const char *key, void *value, size_t capacity, size_t *value_size);
StorageResult storage_set(const char *key, const void *value, size_t value_size);
StorageResult storage_remove(const char *key);
StorageResult storage_flush(void);
StorageResult storage_clear(void);
/* localStorage-shaped synchronous C facade: setItem persists before returning;
 * get_item returns STORAGE_NOT_FOUND (the JS null equivalent) for missing keys.
 * Strings are NUL-terminated UTF-8; embedded U+0000 is not representable here.
 * This is not a JavaScript engine or a JS global binding. */
StorageResult local_storage_set_item(const char *key, const char *value);
StorageResult local_storage_get_item(const char *key, char *value, size_t capacity);
StorageResult local_storage_remove_item(const char *key);
StorageResult local_storage_clear(void);
size_t local_storage_length(void);
/* Returns an internal key pointer in unspecified enumeration order, or NULL. */
const char *local_storage_key(size_t index);
#ifdef __cplusplus
}
#endif
#endif
