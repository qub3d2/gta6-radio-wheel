// What the wheel's Vehicle page switches: the engine, lights, windows, roof, hood and trunk of the vehicle the player is
// in, through the game's natives (build 1.0.2.1), and how each of them is now.
//
// Included by plugin.cpp, after natives.h.
#pragma once

namespace vehicle {

enum Item { kClose, kEngine, kLights, kCabin, kHazard, kWindows, kRoof, kHood, kTrunk, kItems };
const char* const kName[kItems] = {"Close", "Engine", "Headlights", "Interior Light", "Hazard Lights", "Windows", "Roof", "Hood", "Trunk"};

// Light groups. The hazard lights are one of their own: with it on the game turns both indicators off, and an indicator
// turned on turns off the other one.
const uint32_t kHighGroup = 0xE3A0BAC9, kCabinGroup = 0xBD3F844B, kHazardGroup = 0x45497C0D;
// The headlights' modes: those of the game's own menu
enum { kAuto, kLightsOff, kLightsOn };
const int kHoodDoor = 4, kTrunkDoor = 5;

inline Vehicle mine() {
    const Ped me = PLAYER::PLAYER_PED_ID();
    if (!PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE)) return {};
    return vh::invoke<Entity>(0xE5D157829F6B52FEull, me, FALSE);  // GET_VEHICLE_PED_IS_USING
}
inline bool driving(Vehicle v) { return VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) == PLAYER::PLAYER_PED_ID(); }
inline bool hasDoor(Vehicle v, int door) { return vh::invoke<BOOL>(0x668E1BDBC2DA5019ull, v, door) != FALSE; }
inline bool doorOpen(Vehicle v, int door) { return vh::invoke<float>(0x098A5D55219FEBD4ull, v, door) > 0.05f; }
inline bool running(Vehicle v) { return vh::invoke<BOOL>(0xD33613CFE552CF8Aull, v) != FALSE; }
inline bool lit(Vehicle v, uint32_t group) { return vh::invoke<BOOL>(0x67AB7A0838693A63ull, v, group) != FALSE; }
inline int lights(Vehicle v) { return static_cast<int>(vh::invoke<Hash>(0x869C1F4818C690F1ull, v)); }
inline int roof(Vehicle v) { return static_cast<int>(vh::invoke<Hash>(0xB0FD0B996326BA85ull, v)); }  // 0 up, 1 going down, 2 down, 3 going up

// The game has no native that tells whether the windows are down, so this is what the wheel last did to them.
inline Vehicle g_windowsDown;
// Its engine was turned off here, and is not to start by itself until the player leaves it.
inline Vehicle g_engineOff;
// A door asked to open, as the game sometimes lets the first ask go by: asked once more if it hasn't moved by then.
struct Again {
    Vehicle v;
    int door;
    ULONGLONG at;  // 0: nothing to do
};
inline Again g_again;
// The roof was switched while it was moving, when the game takes no notice: turned once it has come to rest.
struct RoofNext {
    Vehicle v;
    bool open;
    bool set;
};
inline RoofNext g_roofNext;

inline void moveRoof(Vehicle v, bool open) {  // not at once
    if (open) vh::invoke<void>(0x2B04D92D74EB602Dull, v, FALSE);  // LOWER_CONVERTIBLE_ROOF
    else vh::invoke<void>(0x7B979FB614C5499Eull, v, FALSE);       // RAISE_CONVERTIBLE_ROOF
}
inline bool roofOpen(Vehicle v) {  // or on its way there
    if (g_roofNext.set && g_roofNext.v == v) return g_roofNext.open;
    const int now = roof(v);
    return now == 1 || now == 2;
}

// Whether the vehicle has it, and the player can reach it: a passenger only the windows and the light above them.
inline bool has(Vehicle v, int item) {
    switch (item) {
    case kClose: return true;
    case kEngine: case kLights: case kHazard: return driving(v);
    case kCabin: case kWindows: return hasDoor(v, 0);
    case kRoof: return driving(v) && VEHICLE::IS_VEHICLE_A_CONVERTIBLE(v, FALSE);
    case kHood: return driving(v) && hasDoor(v, kHoodDoor);
    case kTrunk: return driving(v) && hasDoor(v, kTrunkDoor);
    }
    return false;
}

// How it is now: the word under its name, and its picture (gamelogos.cpp).
struct State {
    const char* word;
    const char* file;
};
inline State state(Vehicle v, int item) {
    const auto two = [](bool on, const char* yes, const char* no, const char* onFile, const char* offFile) { return on ? State{yes, onFile} : State{no, offFile}; };
    switch (item) {
    case kEngine: return two(running(v), "On", "Off", "car_engine_on.png", "car_engine.png");
    case kLights:
        switch (lights(v)) {
        case kAuto: return {"Automatic", "car_lights_auto.png"};
        case kLightsOn: return two(lit(v, kHighGroup), "High Beams", "On", "car_lights_high.png", "car_lights_on.png");
        }
        return {"Off", "car_lights.png"};
    case kCabin: return two(lit(v, kCabinGroup), "On", "Off", "car_cabin_on.png", "car_cabin.png");
    case kHazard: return two(lit(v, kHazardGroup), "On", "Off", "car_hazard_on.png", "car_hazard.png");
    case kWindows: return two(g_windowsDown == v, "Open", "Closed", "car_windows_on.png", "car_windows.png");
    case kRoof: return two(roofOpen(v), "Open", "Closed", "car_roof_on.png", "car_roof.png");
    case kHood: return two(doorOpen(v, kHoodDoor), "Open", "Closed", "car_hood_on.png", "car_hood.png");
    case kTrunk: return two(doorOpen(v, kTrunkDoor), "Open", "Closed", "car_trunk_on.png", "car_trunk.png");
    }
    return {"", ""};
}

inline void turn(Vehicle v, int item) {
    if (!v.valid() || !has(v, item)) return;
    switch (item) {
    case kEngine: {
        const bool on = !running(v);
        // the last one: it stays off until it is turned on again, not until the next touch of the throttle
        VEHICLE::SET_VEHICLE_ENGINE_ON(v, on, TRUE, !on);
        g_engineOff = on ? Vehicle{} : v;
        break;
    }
    case kLights: {  // automatic, on, high beams, off, as they follow in the game's menu
        const int now = lights(v);
        const bool high = now == kLightsOn && lit(v, kHighGroup);
        const int next = now == kAuto ? kLightsOn : now == kLightsOn ? (high ? kLightsOff : kLightsOn) : kAuto;
        vh::invoke<void>(0x4F5D183C846CFE99ull, v, next, 0, 0);  // _SET_HEADLIGHT_STATE_OF_VEHICLE
        VEHICLE::SET_VEHICLE_FULLBEAM(v, now == kLightsOn && !high);
        break;
    }
    case kCabin: VEHICLE::SET_VEHICLE_INTERIORLIGHT(v, !lit(v, kCabinGroup)); break;
    case kHazard:
        vh::invoke<void>(0x322DBCF7D628E999ull, v, kHazardGroup, static_cast<BOOL>(!lit(v, kHazardGroup)), 0, 0);  // _SET_LIGHTS_STATE, which holds them so
        vh::invoke<void>(0xE4DD7ADCA161102Bull, v, kHazardGroup, FALSE, 0, 0);  // lets go of them: they stay as they are, and the game can change them again
        break;
    case kWindows:
        if (g_windowsDown == v) {
            for (int i = 0; i < 4; ++i) VEHICLE::ROLL_UP_WINDOW(v, i);
            g_windowsDown = {};
        } else {
            VEHICLE::ROLL_DOWN_WINDOWS(v);
            g_windowsDown = v;
        }
        break;
    case kRoof: {
        const int now = roof(v);
        const bool open = !roofOpen(v);
        if (now == 1 || now == 3) {
            g_roofNext = {v, open, true};
        } else {
            g_roofNext = {};
            moveRoof(v, open);
        }
        break;
    }
    case kHood: case kTrunk: {
        const int door = item == kHood ? kHoodDoor : kTrunkDoor;
        g_again = {};
        if (doorOpen(v, door)) {
            VEHICLE::SET_VEHICLE_DOOR_SHUT(v, door, FALSE);
        } else {
            VEHICLE::SET_VEHICLE_DOOR_OPEN(v, door, FALSE, FALSE);
            g_again = {v, door, GetTickCount64() + 600};
        }
        break;
    }
    }
}

// Each frame: what is still to be done, and a vehicle left with its engine off starts as usual the next time.
inline void tick() {
    if (g_again.at && GetTickCount64() >= g_again.at) {
        if (g_again.v == mine() && !doorOpen(g_again.v, g_again.door)) VEHICLE::SET_VEHICLE_DOOR_OPEN(g_again.v, g_again.door, FALSE, FALSE);
        g_again = {};
    }
    if (g_roofNext.set) {
        const int now = g_roofNext.v == mine() ? roof(g_roofNext.v) : -1;
        if (now == 0 || now == 2) {
            if ((now == 2) != g_roofNext.open) moveRoof(g_roofNext.v, g_roofNext.open);
        }
        if (now != 1 && now != 3) g_roofNext = {};
    }
    if (!g_engineOff.valid() || g_engineOff == mine()) return;
    if (ENTITY::DOES_ENTITY_EXIST(g_engineOff) && !running(g_engineOff)) VEHICLE::SET_VEHICLE_ENGINE_ON(g_engineOff, FALSE, TRUE, FALSE);
    g_engineOff = {};
}

}  // namespace vehicle
