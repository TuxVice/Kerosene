// what outlives a copy of kerosene: the environment, named events and named mappings, kept for the life of the game
//
// windows keeps these in the process, so the next copy (a reload) finds what the last one left. here a page of shared
// memory named for the process (/kerosene.<pid>) holds them, found again by each copy. what it points to is on the
// process's heap or mapped, never in a copy's own memory, and is plain data: no code of a copy that's gone runs on it
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace kero::kept {

/** an event: a kept one has a name, any other is this copy's */
struct Event {
    std::atomic<uint32_t> state;  // 1 set, 0 not: a futex
    uint32_t manual;              // manual reset: a wait doesn't reset it
    int32_t refs;                 // handles open on it, in any copy (under the lock)
    char name[96];
};

constexpr int kNameMost = 95;
constexpr int kVarNameMost = 127;

/** the table's lock: every call below takes it, so take it yourself only around several */
void lock();
void unlock();

/**
 * a variable of the environment kept for the process
 *
 * @param name its name, without regard to case as on windows
 * @param out its value, malloc'd (free it), or null when it was cleared
 * @param size its length
 *
 * @returns {bool} false when kerosene neither set nor cleared it: the real environment has the say
 */
bool getVar(const char* name, char** out, size_t* size);

/**
 * set or clear a variable
 *
 * @param name its name
 * @param value its value, null to clear it (the real environment's too)
 *
 * @returns {bool} false when there's no room for another
 */
bool setVar(const char* name, const char* value);

/**
 * the event of a name, made when there's none yet
 *
 * @param name the name (at most kNameMost bytes)
 * @param manual its reset when made here
 * @param initial its state when made here
 * @param make whether to make one
 * @param made set when it was made here
 *
 * @returns {Event*} the event with a reference taken, or null (none, or no room)
 */
Event* namedEvent(const char* name, bool manual, bool initial, bool make, bool* made);

/** a new event of no name, with one reference */
Event* newEvent(bool manual, bool initial);

/** give a reference to an event back: the last one frees it, and its name goes */
void releaseEvent(Event* event);

/**
 * the memory of a mapping's name, made when there's none yet: kept until the game ends
 *
 * @param name the name
 * @param size its size when made here
 * @param made set when it was made here
 * @param have its size
 *
 * @returns {void*} the memory, zeroed when made, or null
 */
void* namedMapping(const char* name, size_t size, bool* made, size_t* have);

}  // namespace kero::kept
