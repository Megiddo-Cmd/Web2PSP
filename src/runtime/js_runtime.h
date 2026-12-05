#ifndef WEB2PSP_JS_RUNTIME_H
#define WEB2PSP_JS_RUNTIME_H
#include "project_bundle.h"
#include "input.h"
#include <stddef.h>
#include <stdint.h>

typedef struct JsRuntime JsRuntime;

JsRuntime *js_runtime_create(const ProjectBundle *bundle);
void js_runtime_destroy(JsRuntime *runtime);
/* Evaluate JavaScript source; returns 1 on success, 0 on script error. */
int js_runtime_eval(JsRuntime *runtime, const char *source, size_t length,
                    const char *filename);
/* Execute inline and relative external classic <script> tags in an HTML page. */
int js_runtime_run_html(JsRuntime *runtime, const char *html, size_t length,
                        const char *html_path);
const char *js_runtime_last_error(const JsRuntime *runtime);
/* Read-only 512-stride ARGB Canvas surface for the PSP renderer. */
const uint32_t *js_runtime_canvas_pixels(const JsRuntime *runtime);
void js_runtime_pump(JsRuntime *runtime, uint64_t now_ms);
void js_runtime_dispatch_input(JsRuntime *runtime, const InputEvent *event);
/* Returns 1 when document.body.textContent changed and copies a NUL string. */
int js_runtime_take_text_update(JsRuntime *runtime, char *out, size_t capacity);

#endif
