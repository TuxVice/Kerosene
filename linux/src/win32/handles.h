// handles: small numbers, as windows gives, for this copy's objects (threads, events, files, searches, mappings)
#pragma once

#include <atomic>

#include <windows.h>

namespace kero::handles {

enum class Kind { Thread, Event, File, Find, Mapping };

/** what a handle names: counted, so a thread's object outlives the handle closed while it runs */
struct Object {
    explicit Object(Kind k) : kind(k) {}
    Object(const Object&) = delete;
    Object& operator=(const Object&) = delete;
    virtual ~Object() = default;

    const Kind kind;
    std::atomic<int> refs{1};
};

/**
 * a new handle for an object
 *
 * @param object the object: the handle takes this reference
 *
 * @returns {HANDLE} the handle, a multiple of 4 as on windows
 */
HANDLE add(Object* object);

/**
 * the object a handle names, with a reference taken (release it)
 *
 * @param handle the handle: any value, checked first
 * @param kind the kind it must be
 *
 * @returns {Object*} the object, or null (ERROR_INVALID_HANDLE)
 */
Object* take(HANDLE handle, Kind kind);

template <typename T>
T* take(HANDLE handle) {
    return static_cast<T*>(take(handle, T::kKind));
}

/** take a reference to an object */
void retain(Object* object);

/** give a reference back: the last one deletes it */
void release(Object* object);

/**
 * close a handle
 *
 * @param handle the handle
 *
 * @returns {bool} false when it named nothing
 */
bool close(HANDLE handle);

}  // namespace kero::handles
