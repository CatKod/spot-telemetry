/* SPDX-License-Identifier: GPL-3.0-only */
/* The engine's own vocabulary - a turn, a reply - plus the handful of engine
 * facts the console prints. Plain types only, so this can be included by
 * anything that talks to the model without dragging in model internals.
 *
 * This is the reference project's `net_iface.h` with the network half removed:
 * there is no server here to have an interface with. */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* One turn of a conversation, as the caller of the engine writes it. `role` is
 * "user" or "assistant"; `text` is the content of that turn in plain text, with
 * this model's own <think> and <tool_call> markers kept in it for an assistant
 * turn. Both point at the caller's memory and are used only during the call. */
typedef struct {
    const char *role;
    const char *text;
} nd_turn;

/* A piece of generated text, in the order the model produced it - the marked
 * regions (<think>, <tool_call>) are still in it, exactly as they arrive. Set on
 * a request to have the answer streamed out of the engine while it is being
 * written; the engine's own semantics are unchanged either way. Return 0 from
 * the callback to stop generating, non-zero to continue. */
typedef int (*engine_token_cb)(void *ud, const char *piece);

typedef struct {
    char    *text;             /* full generated text, NUL-terminated */
    size_t   text_cap;
    float   *confidence;       /* optional out: <0 when the model has no head */
    uint32_t *prefill_tokens;  /* optional outs */
    uint32_t *decode_tokens;
    double   *prefill_ms;
    double   *decode_ms;
    uint32_t *cached_tokens;   /* prompt tokens this lane did not decode again */
    int      max_new_tokens;   /* in: cap on generated tokens */
    engine_token_cb on_token;  /* in: stream as it goes, or NULL */
    void     *on_token_ud;
} engine_reply;

/* Safe to call from another task. `lane` is which model instance the request
 * should be answered by (0 is the one the console uses); the engine answers with
 * that instance, or with a free one if it is busy, or waits. Returns false if no
 * model is loaded or the request was rejected before generation.
 *
 * The turns are one conversation: the last turn is the question, and the turns
 * before it are the answer already given and the questions before that. A lane
 * remembers what it decoded for the turns before this request, so a follow-up
 * turn pays only for its own tokens. One user turn is what a single question
 * looks like; engine_generate() is that case written out. */
bool engine_generate_turns(const nd_turn *turns, int n_turns, engine_reply *rep, int lane);
bool engine_generate(const char *query, engine_reply *rep, int lane);

bool        engine_ready(void);
const char *engine_model_name(void);
const char *engine_tools_json(void);
int         engine_max_new_tokens(void);
/* How many positions the model attends to at once, and how many of those the tool
 * prefix takes before any request arrives. */
int         engine_context_positions(void);
int         engine_prefix_positions(void);
/* The version this image was built with, from the VERSION file. */
const char *engine_app_version(void);
/* The longest turn text the engine will take rather than quietly cut. */
int         engine_max_text_bytes(void);
int         engine_sessions(void);          /* model instances resident */
int         engine_session_core(int lane);  /* core that lane's instance runs on, -1 */
long long   engine_uptime_s(void);
void        engine_heap(size_t *internal_free, size_t *psram_free);
