// Mouse look: SDL relative motion feeds the aim state in `port_mouse.h`, which the game reads
// from CPlayer (body yaw) and CFirstPersonCamera (view direction). The Prime port drives the
// same state from its own hooks; this is the part that only needs SDL, so it lives in the
// platform layer and is built by `mp_port_audio`, the target with SDL on its include path.
//
// `MP2_MOUSE_AIM=1` turns it on. Off by default: a pad, or the keyboard map in
// `port_events.cpp`, is the retail-shaped way to play, and mouse aim changes movement and
// turning, so it stays opt-in until it has had more play time.

#include "port_mouse.h"
#include "port_radial.h"

#include "port_overlay_internal.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

namespace {

float storedTravelx =0.0f;
float storedTravely = 0.0f;
PortMouse::AimState sAim;
bool sEnabled = false;
bool sStickEnabled = false;
bool sKeyboardCStickHeld = false;
// The Java UI thread can flip this through a layout change while the game thread reads it in
// UpdateAim, so it is atomic unlike the mouse's and the stick's flags.
std::atomic<bool> sTouchEnabled{false};
bool sReadEnv = false;
bool sCaptured = false;
bool sAiming = false;
bool sUiActive = false;
float sSensitivity = 0.0035f; // radians per pixel, the Prime port's default
// MP1's "Separate vertical speed" for the mouse: vertical counts turn at sSensitivityY.
bool sSensitivitySplit = false;
float sSensitivityY = 0.0035f;
int sMouseDpi = 800; // only for F1's cm/360 readout
float sStickAimRate = 900.f;  // aim pixels per second at full stick deflection
// MP1's "Separate vertical speed": with the split on, up and down use their own rate.
bool sStickAimSplit = false;
float sStickAimRateY = 900.f;
float sTouchAimSpeed = 2.25f; // aim pixels per dp, the Prime port's touch_aim_speed default
float sTouchAimSpeedY = 2.25f; // PortTouch pushes its vertical speed (the same one, unsplit)
bool sInvertX = false;
bool sInvertY = false;
// The aim's down state is set by the UI thread (a finger lift) and read every tick by the game
// thread, so it is atomic rather than mutex-guarded: it is a flag, not a value to accumulate.
std::atomic<bool> sTouchAimDown{false};
// Set by the first finger-down and kept until Reset: like MP1's direct aim, a drag leaves the
// view where it was aimed instead of handing it back to the free-look pitch (which is level).
std::atomic<bool> sTouchAimLatched{false};
std::atomic<uint64_t> sTouchHoldUntilNs{0};
float sPendingX = 0.f;
float sPendingY = 0.f;
float sFrameX = 0.f;
float sFrameY = 0.f;
// "Gyro also turns the camera" (MP1's sGyroCameraPending): view travel in mouse pixels beside the
// pointer's, pending and latched with it.
float sCameraPendingX = 0.f;
float sCameraPendingY = 0.f;
float sCameraFrameX = 0.f;
float sCameraFrameY = 0.f;
// The stick's part of the latched frame: under pointer aim with the gyro driving it turns the
// camera instead of moving the pointer (MP1's sStickFrame).
float sStickFrameX = 0.f;
float sStickFrameY = 0.f;
bool sGyroDrivesAim = false;
// Reset aim (PollPortActions): 0 none, 1 the usual, 2 both pointer and camera.
std::atomic<int> sResetAimRequest{0};
// The stick's part of sPendingX/Y (PresentedAimDelta shows only a tick's fraction of it), and
// whether the last tick applied the aim, with the dt it was given.
float sStickPendingX = 0.f;
float sStickPendingY = 0.f;
bool sAppliedLastTick = false;
float sLastTickDt = 1.f / 60.f;
// Pointer aim (MP1's sPointerAim/sPointerAimFree), configured each tick by CPlayer.
PortMouse::PointerAim sPointer;
// The last update left the pointer free under a lock (lock-on free aim).
bool sLockFree = false;
bool sPointerEnabled = false;
bool sPointerFree = true;
//The AI Is thinking and wasting electricity... ugh...
// The console's `pointeraim <x> <y>` holds the pointer there (free, the view not turned) until
// `pointeraim 0 0`, so a harness can aim it without a mouse.
bool sDebugHold = false;
float sPointerBox = 0.7f;
float sPointerTurnRate = PortMouse::kPi;

// Pending travel is written by the UI thread (AddTouchAim) and latched by the game thread
// (BeginFrame, and the clears), so every read or write of it takes this lock. The mouse's
// AddMotion and the stick's AddStickAim run on the game thread itself, which is also the only
// thread that latches, so those two need no lock of their own. The clear lives here rather
// than at each call site so that SetCapture - which Reset calls - takes the lock on its own.
std::mutex sPendingMutex;

constexpr float kTouchSpringHoldSeconds = 0.35f;

void ClearPendingTravel() {
  std::lock_guard< std::mutex > lock(sPendingMutex);
  sPendingX = sPendingY = sFrameX = sFrameY = 0.f;
  sStickPendingX = sStickPendingY = sStickFrameX = sStickFrameY = 0.f;
  sCameraPendingX = sCameraPendingY = sCameraFrameX = sCameraFrameY = 0.f;
}

float ClampTouchAimSpeed(float pixelsPerDp) {
  return pixelsPerDp < 0.25f ? 0.25f : pixelsPerDp > 10.f ? 10.f : pixelsPerDp;
}

bool EnvFlag(const char* name) {
  const char* value = std::getenv(name);
  return value != nullptr && *value != '\0' && std::strcmp(value, "0") != 0;
}

// A flag that falls back to the value the settings file loaded: unset means "the file's", and
// anything set wins, including a literal 0.
bool EnvFlagOr(const char* name, bool fallback) {
  return std::getenv(name) != nullptr ? EnvFlag(name) : fallback;
}

void ReadEnv() {
  if (sReadEnv) {
    return;
  }
  sReadEnv = true;
  // The settings file first, then the MP2_* environment on top, so a file value is the default
  // and an environment variable still wins for one run. The file's keys reach these variables
  // through the setters below; they see sReadEnv already set, so nothing recurses.
  PortOverlaySettings::LoadSettings();
  sEnabled = EnvFlagOr("MP2_MOUSE_AIM", sEnabled);
  sStickEnabled = EnvFlagOr("MP2_TWIN_STICK", sStickEnabled);
  sInvertX = EnvFlagOr("MP2_MOUSE_INVERT_X", sInvertX);
  sInvertY = EnvFlagOr("MP2_MOUSE_INVERT_Y", sInvertY);
  sStickAimSplit = EnvFlagOr("MP2_STICK_AIM_SPLIT", sStickAimSplit);
  if (const char* rate = std::getenv("MP2_STICK_AIM_RATE")) {
    const float value = static_cast< float >(std::atof(rate));
    if (std::isfinite(value) && value > 0.f) {
      sStickAimRate = value;
    }
  }
  if (const char* rate = std::getenv("MP2_STICK_AIM_RATE_Y")) {
    const float value = static_cast< float >(std::atof(rate));
    if (std::isfinite(value) && value > 0.f) {
      sStickAimRateY = value;
    }
  }
  if (const char* sens = std::getenv("MP2_MOUSE_SENS")) {
    const float value = static_cast< float >(std::atof(sens));
    if (std::isfinite(value) && value > 0.f) {
      sSensitivity = value;
    }
  }
  sSensitivitySplit = EnvFlagOr("MP2_MOUSE_SENS_SPLIT", sSensitivitySplit);
  if (const char* sens = std::getenv("MP2_MOUSE_SENS_Y")) {
    const float value = static_cast< float >(std::atof(sens));
    if (std::isfinite(value) && value > 0.f) {
      sSensitivityY = value;
    }
  }
  // No MP2_TOUCH_AIM flag here: `PortTouch` owns that switch (its AimEnabled) and turns this
  // source on through SetTouchEnabled, so there is one answer to "is the layout aiming by
  // drag".
  if (const char* speed = std::getenv("MP2_TOUCH_AIM_SPEED")) {
    const float value = static_cast< float >(std::atof(speed));
    if (std::isfinite(value)) {
      sTouchAimSpeed = ClampTouchAimSpeed(value);
    }
  }
}

// Aurora owns the only window, so the first one SDL knows about is the game's (the same
// approach the Prime port's debug overlay uses).
SDL_Window* GameWindow() {
  static SDL_Window* sWindow = nullptr;
  if (sWindow == nullptr) {
    int count = 0;
    if (SDL_Window** windows = SDL_GetWindows(&count)) {
      for (int i = 0; i < count; ++i) {
        if ((SDL_GetWindowFlags(windows[i]) & SDL_WINDOW_INPUT_FOCUS) != 0) {
          sWindow = windows[i];
          break;
        }
      }
      if (sWindow == nullptr && count > 0) {
        sWindow = windows[0];
      }
    }
  }
  return sWindow;
}

bool sPhotoOwnsCapture = false;

// Relative capture is what makes the motion relative and keeps the desktop cursor out of the
// game; leaving it off outside gameplay keeps the cursor usable for menus and the desktop.
void ApplyCapture(bool captured) {
  if (captured == sCaptured) {
    return;
  }
  sCaptured = captured;
  // One line per change, so a run's log says whether the mouse ever took the view.
  std::fprintf(stderr, "[mouse] %s\n", captured ? "captured: aim owns the view" : "released");
  if (SDL_Window* window = GameWindow()) {
    SDL_SetWindowRelativeMouseMode(window, captured);
  }
  if (captured) {
    SDL_HideCursor();
  } else {
    SDL_ShowCursor();
    ClearPendingTravel();
  }
}

// Everything but photo mode (UpdateAim, SetUiActive, Reset, which a disabled touch source runs
// every frame) is shut out while photo mode owns the grab.
void SetCapture(bool captured) {
  if (!sPhotoOwnsCapture) {
    ApplyCapture(captured);
  }
}

// MP1's PointerAimScale: aim travel (pixels at the reference sensitivity) to the pointer's
// -1..1 range, so a mouse crosses the screen in one window's width of travel.
void PointerAimScale(float& sx, float& sy) {
  int width = 0, height = 0;
  SDL_Window* window = GameWindow();
  if (window == nullptr || !SDL_GetWindowSize(window, &width, &height) || width <= 0 ||
      height <= 0) {
    width = 640;
    height = 480;
  }
  sx = PortMouse::PointerUnitsPerCount(static_cast< float >(width), sSensitivity);
  sy = PortMouse::PointerUnitsPerCount(static_cast< float >(height), sSensitivity);
}

} // namespace

namespace PortMouse {

bool Enabled() {
  ReadEnv();
  return sEnabled;
}

void SetEnabled(bool enabled) {
  ReadEnv();
  sEnabled = enabled;
  if (!enabled && !sStickEnabled && !sTouchEnabled.load()) {
    Reset();
  }
}

bool StickEnabled() {
  ReadEnv();
  return sStickEnabled;
}

bool StickOwnsCStick() {
  ReadEnv();
  return sStickEnabled && !(sEnabled && sKeyboardCStickHeld);
}

void SetKeyboardCStickHeld(bool held) { sKeyboardCStickHeld = held; }

void SetStickEnabled(bool enabled) {
  ReadEnv();
  sStickEnabled = enabled;
  if (!enabled && !sEnabled && !sTouchEnabled.load()) {
    Reset();
  }
}

float StickAimRate() {
  ReadEnv();
  return sStickAimRate;
}

void SetStickAimRate(float pixelsPerSecond) {
  ReadEnv();
  if (std::isfinite(pixelsPerSecond) && pixelsPerSecond > 0.f) {
    sStickAimRate = pixelsPerSecond;
  }
}

bool StickAimSplit() {
  ReadEnv();
  return sStickAimSplit;
}

void SetStickAimSplit(bool enabled) {
  ReadEnv();
  sStickAimSplit = enabled;
}

float StickAimRateY() {
  ReadEnv();
  return sStickAimRateY;
}

void SetStickAimRateY(float pixelsPerSecond) {
  ReadEnv();
  if (std::isfinite(pixelsPerSecond) && pixelsPerSecond > 0.f) {
    sStickAimRateY = pixelsPerSecond;
  }
}

void AddStickAim(float x, float y, float dt) {
  if (!sStickEnabled || sUiActive || dt <= 0.f || !std::isfinite(x) || !std::isfinite(y)) {
    return;
  }
  if (x * x + y * y < 0.04f) {
    return; // inside the dead zone; a resting stick must not creep the view
  }
  // Keep the stick's own pixels/second tuning independent of mouse sensitivity. Store
  // mouse-equivalent counts so pointer, gyro-camera routing and presentation can still
  // aggregate sources without rescaling the mouse, touch or gyro contributions.
  const float dx = AimPixelsAsCounts(x * sStickAimRate * dt, sSensitivity);
  // The aim's dy is screen-down positive, the stick's y is up positive.
  const float dy = AimPixelsAsCounts(-y * (sStickAimSplit ? sStickAimRateY : sStickAimRate) * dt,
                                    sSensitivity);
  // Same thread as the latch (see sPendingMutex), but PresentedAimDelta reads both under the lock.
  std::lock_guard< std::mutex > lock(sPendingMutex);
  sPendingX += dx;
  sPendingY += dy;
}

bool TouchEnabled() {
  ReadEnv();
  return sTouchEnabled.load();
}

void SetTouchEnabled(bool enabled) {
  ReadEnv();
  sTouchEnabled = enabled;
  // Turning the layout's drag-to-aim off is the same shape as releasing the mouse: with no
  // source left, the aim must not keep a stale yaw for the next one to snap to.
  if (!enabled && !sEnabled && !sStickEnabled) {
    Reset();
  }
}

void AddTouchAim(float dxDp, float dyDp) {
  // A disabled source must not accumulate travel: the game thread early-outs before it
  // latches, so the pixels would sit here and burst the moment the source came back.
  if (!sTouchEnabled.load() || !std::isfinite(dxDp) || !std::isfinite(dyDp)) {
    return;
  }
  // Plain drags feed deltas only (MP1's model); the deltas themselves claim the view.
  sTouchAimLatched = true;
  std::lock_guard< std::mutex > lock(sPendingMutex);
  //IDK IF THIS IS MOUSE
  sPendingX += dxDp * sTouchAimSpeed;
  sPendingY += dyDp * sTouchAimSpeedY;
}

void SetTouchAimDown(bool down) {
  sTouchAimDown = down;
  if (down) {
    sTouchAimLatched = true;
  }
}

void SpringSwipe() {
  sTouchHoldUntilNs = SDL_GetTicksNS() + static_cast< uint64_t >(kTouchSpringHoldSeconds * 1e9);
}

bool TouchAimActive() {
  return sTouchEnabled.load() &&
         (sTouchAimDown.load() || SDL_GetTicksNS() < sTouchHoldUntilNs.load());
}

float TouchAimSpeed() {
  ReadEnv();
  return sTouchAimSpeed;
}

void SetTouchAimSpeed(float pixelsPerDp) {
  ReadEnv();
  if (std::isfinite(pixelsPerDp)) {
    sTouchAimSpeed = ClampTouchAimSpeed(pixelsPerDp);
  }
}

float TouchAimSpeedY() {
  ReadEnv();
  return sTouchAimSpeedY;
}

void SetTouchAimSpeedY(float pixelsPerDp) {
  ReadEnv();
  if (std::isfinite(pixelsPerDp)) {
    sTouchAimSpeedY = ClampTouchAimSpeed(pixelsPerDp);
  }
}

void SetUiActive(bool active) {
  sUiActive = active;
  if (active) {
    PortRadial::Cancel();
    sAiming = false;
    SetCapture(false);
  }
}

bool UiActive() { return sUiActive; }

bool Captured() { return sCaptured; }

void UpdateIdleCursor(bool mouseInput, bool keepVisible) {
  constexpr Uint64 kIdleNs = 2'000'000'000;
  static Uint64 sLastInputNs = 0;
  static bool sIdleHidden = false;
  const Uint64 now = SDL_GetTicksNS();
  if (mouseInput || keepVisible || sUiActive || sLastInputNs == 0) {
    sLastInputNs = now;
  }
  if (sCaptured) {
    // ApplyCapture hid it, and shows it again on release; the idle state starts over from there.
    sIdleHidden = false;
    return;
  }
  const bool hide = now - sLastInputNs >= kIdleNs;
  if (hide != sIdleHidden) {
    sIdleHidden = hide;
    if (hide) {
      SDL_HideCursor();
    } else {
      SDL_ShowCursor();
    }
  }
}

void AddMotion(float dx, float dy) {
  if (!sCaptured || !std::isfinite(dx) || !std::isfinite(dy)) {
    return;
  }
  if (sSensitivitySplit) {
    // Vertical counts become the horizontal-equivalent counts that turn at the Y sensitivity.
    const float ratio = sSensitivityY / sSensitivity;
    if (std::isfinite(ratio) && ratio > 0.f) {
      dy *= ratio;
    }
  }
  sPendingX += dx;
  sPendingY += dy;
}
bool AimTravel(float& dx, float&  dy) {
  if (PortRadial::Capturing() || sUiActive) { dx = dy = 0.f; return false; }
  dx = storedTravelx;
  dy = storedTravely;
  //Not exactly outsmarting the AI here, at least I named the variables differently
  //Now I'm gonna ask it where exactly do I wire in the reticle struct?
  //I also need to wire reticle.Reset into this
  //Multiplayer is gonna be so broken after this lol
  return true;
}
// Photo mode (PortPhoto) owns the grab while active: UpdateAim is not reached then, so whatever
// gameplay left grabbed is released here unless the free camera's mouse look wants it, and
// nothing else (SetCapture) can change it. EndPhotoCapture hands it back, released, so
// gameplay's next UpdateAim re-grabs normally.
void SetPhotoCapture(bool want) {
  sPhotoOwnsCapture = true;
  ApplyCapture(want);
}

void EndPhotoCapture() {
  if (sPhotoOwnsCapture) {
    sPhotoOwnsCapture = false;
    ApplyCapture(false);
  }
}

bool TakePhotoLook(float& yawDegrees, float& pitchDegrees) {
  ReadEnv();
  std::lock_guard< std::mutex > lock(sPendingMutex);
  const float dx = sFrameX;
  const float dy = sFrameY;
  sFrameX = sFrameY = 0.f;
  if (dx == 0.f && dy == 0.f) {
    return false;
  }

  return true;
}

void AddGyroPointer(float yaw, float pitch, float dt, float sweep, float scaleY) {
  if (!std::isfinite(yaw) || !std::isfinite(pitch) || !(dt > 0.f) || !(sweep > 0.f) || !std::isfinite(scaleY)) {
    return;
  }
  // MP1's PollGyro pointer branch: `sweep` radians of pad turn cross the screen (2 pointer units)
  // at the same pixels per degree both ways, so divide out the window and mouse scaling the
  // pointer applies to pending travel. No inversion.
  float px = 0.f, py = 0.f;
  PointerAimScale(px, py);
  if (!(px > 0.f)) {
    return;
  }

}

void AddGyroCamera(float yaw, float pitch, float dt, float sensitivity, float sensitivityY) {
  ReadEnv();
  if (!std::isfinite(yaw) || !std::isfinite(pitch) || !(dt > 0.f) || !(sSensitivity > 0.f)) {
    return;
  }
 
}

void SetGyroDrivesAim(bool drives) { sGyroDrivesAim = drives; }

void RequestResetAim(bool both) { sResetAimRequest.store(both ? 2 : 1, std::memory_order_release); }

void BeginTick() {
  // The UI thread may be adding travel right now; latch and clear in one lock so a late
  // addition lands in this tick or the next, never in neither.
  std::lock_guard< std::mutex > lock(sPendingMutex);
  sAppliedLastTick = false;
  sFrameX = sPendingX;
  sFrameY = sPendingY;
  storedTravelx = sFrameX;
  storedTravely = sFrameY;
  sPendingX = 0.f;
  sPendingY = 0.f;
}

bool UpdateAim(bool active, bool locked, float x, float y, float z, float dt, bool pointerLock,
               bool pointerHold) {
                //taken from the AI, I'm tired boss
  if (PortRadial::Capturing()) {
    if (!PortRadial::TouchOwnsSelection())
      PortRadial::Transport().AddTravel(sFrameX - sStickFrameX, sFrameY - sStickFrameY);
    sFrameX = sFrameY = sStickFrameX = sStickFrameY = 0.f;
    sCameraFrameX = sCameraFrameY = 0.f;
    SetCapture(active && sEnabled);
    return !true;
  }
  if ((!sEnabled && !sStickEnabled && !sTouchEnabled.load()) || sUiActive) {

    SetCapture(false);
    return true;
  }
  sResetAimRequest.exchange(0, std::memory_order_acq_rel);
  sAiming = active && sEnabled;
  if (sAiming &&!locked){
    sAim.Synchronize(x, y, z);
  }
  SetCapture(active && sEnabled);
  return sAiming && (!locked );;
}

// Gonna ask where I need to actually wire in the reticle to the pointer instead of just
// i dunno slapping it somewhere and hoping for the best
// it's thinking, ugh this is using large amounts of electricity, it would be way more
// green to ask the ai to port it itself, but then it would be "AI SLOP"

void SetPointerAim(bool enabled, float box, float turnRate) {
  //sneaky
  sPointerEnabled = true;
  if (enabled != sPointerEnabled) {

  }
  if (std::isfinite(box)) {
    sPointerBox = box < 0.f ? 0.f : box > 0.99f ? 0.99f : box;
  }
  if (std::isfinite(turnRate) && turnRate >= 0.f) {
    sPointerTurnRate = turnRate;
  }
}

bool PointerAimEnabled() { return sPointerEnabled; }

bool LockFreeAimActive() { return sLockFree; }

bool PointerAimPosition(float& x, float& y) {
  x = sPointer.x;
  y = sPointer.y;
  return sPointerFree;
}
//DONE WITH RETICLE WIRING, NOW FOR THE HARD CAMERA STUFF

void SetPointerAimPosition(float x, float y) {
  sPointer.x=x;
  sPointer.y=y;

}

void SetPointerAimHold(bool hold) { sDebugHold = hold; }

void Synchronize(float x, float y, float z) {
  if (Enabled()) {
    sAim.Synchronize(x, y, z);
  }
}

void SetAimAngles(float yawDeg, float pitchDeg) {
  ReadEnv();
  if (!std::isfinite(yawDeg) || !std::isfinite(pitchDeg)) {
    return;
  }
  // The camera builds its direction as (sin -yaw, cos -yaw, sin pitch) and CPlayer turns the
  // body by +yaw, so the world heading `face` names is -yaw here.
  const double radians = -double(yawDeg) * (PortMouse::kPi / 180.f);
  sAim.yaw = static_cast< float >(std::remainder(radians, 2.0 * PortMouse::kPi));
  const double pitch = double(pitchDeg) * (PortMouse::kPi / 180.f);
  const double limit = double(kMaxPitch);
  sAim.pitch = static_cast< float >(pitch < -limit ? -limit : pitch > limit ? limit : pitch);
  sAim.initialized = true;
  // CFirstPersonCamera only consumes the aim while a direct source is on; mouse aim is the one
  // with no input of its own here, so a console run cannot turn it by accident.
  SetEnabled(true);
}

void Reset() {
  sAim.Reset();
  sAiming = false;
  //Forgot that I need the Cmgr UGH
  ClearPendingTravel();
  sPointer.Center();
  // A finger's state belongs to the aim being reset: a held spring must not re-open the view
  // the next frame, and a later down must not inherit a stale hold.
  sTouchAimDown = false;
  sTouchAimLatched = false;
  sTouchHoldUntilNs = 0;
  SetCapture(false);
}

bool Aiming() { return sAiming; }
bool Initialized() { return sAim.initialized; }
float Yaw() { return sAim.yaw; }
float Pitch() { return sAim.pitch; }
float Sensitivity() {
  ReadEnv();
  return sSensitivity;
}

void SetSensitivity(float radiansPerPixel) {
  ReadEnv();
  if (std::isfinite(radiansPerPixel) && radiansPerPixel > 0.f) {
    sSensitivity = radiansPerPixel;
  }
}

bool SensitivitySplit() {
  ReadEnv();
  return sSensitivitySplit;
}

void SetSensitivitySplit(bool enabled) {
  ReadEnv();
  sSensitivitySplit = enabled;
}

float SensitivityY() {
  ReadEnv();
  return sSensitivityY;
}

void SetSensitivityY(float radiansPerPixel) {
  ReadEnv();
  if (std::isfinite(radiansPerPixel) && radiansPerPixel > 0.f) {
    sSensitivityY = radiansPerPixel;
  }
}

int MouseDpi() {
  ReadEnv();
  return sMouseDpi;
}

void SetMouseDpi(int dpi) {
  ReadEnv();
  sMouseDpi = dpi < 100 ? 100 : dpi > 64000 ? 64000 : dpi;
}

bool InvertX() {
  ReadEnv();
  return sInvertX;
}

bool InvertY() {
  ReadEnv();
  return sInvertY;
}

void SetInvertX(bool invert) {
  ReadEnv();
  sInvertX = invert;
}

void SetInvertY(bool invert) {
  ReadEnv();
  sInvertY = invert;
}

} // namespace PortMouse
