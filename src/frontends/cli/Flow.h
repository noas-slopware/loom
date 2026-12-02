// Helpers for commands that are a short conversation with loomd: send a call, wait for the prop that
// carries the answer, send the next one. loomd answers most calls through props, never in reply, and
// drops a call that needs state an earlier call is still building (zoneSetupSet before the setup is
// open, editSave before editLoad answered), so a sequence has to wait.
#pragma once

#include "App.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace loom::cli {

// A dotted path into JSON: "a.b.0.c" (a number indexes a list).
const Json &jpath(const Json &root, const std::string &path);

// Calls `cb(true)` the first time `ready()` holds after a change of the prop `top` (or of any prop when
// `top` is empty), `cb(false)` after `ms` milliseconds. `ready` is not tried before the first change, so
// a stale answer of an earlier request never counts.
void waitProp(App &a, const std::string &top, std::function<bool()> ready, int ms, std::function<void(bool)> cb);

// Same, but also tries `ready()` at once.
void waitPropNow(App &a, const std::string &top, std::function<bool()> ready, int ms, std::function<void(bool)> cb);

// Calls `cb(true)` when the row model `id` has changed and is not loading any more (`cb(false)` after `ms`). Rows of a paged model
// are fetched with Store::ensureRows by the caller.
void waitModel(App &a, const std::string &id, int ms, std::function<void(bool)> cb);

// The usual end of a writer: wait up to a second for loomd's `message`, print it, exit 1 when it reads like a failure.
void finishWithMessage(App &a, int ms = 1000);

// A value typed on the command line: true / false, a number, a JSON value, else the text itself.
Json parseLoose(const std::string &s);

// "on" / "off" / "yes" / "no" / "true" / "false" / "1" / "0".
bool parseSwitch(const std::string &s, bool *out);

// An output of any zone by id, endpoint oid or (a unique prefix of) its name; null with *err set.
const Json *findOutputRow(App &a, const std::string &name, std::string *err);

// The name of a zone by id ("" when unknown).
std::string zoneNameById(App &a, const std::string &id);

// Like finishWithMessage, but a call that loomd answers only when it fails ends with `okText` when no message came.
void finishSent(App &a, const std::string &okText, int ms = 1200);

// Prints `text` (when not empty) and exits 0, or prints it to stderr and exits 1.
void finishWith(App &a, bool ok, const std::string &text);

// Roon's failure wording (Couldn't, can't, ...): what pass 1 used to tell a message is an error.
bool failureWords(const std::string &message);

} // namespace loom::cli
