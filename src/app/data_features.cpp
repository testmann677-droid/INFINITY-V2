// Feature, option and tutorial tables read from Infinity.exe (see analysis/dossiers/*).
// Labels, descriptions and tooltips are the exe's own strings. Numeric defaults/ranges that
// the string dossier could not provide are inferred so the UI and engine have usable values.
#include "data.h"
#include <cstring>

namespace app {

template <typename T, int N>
constexpr int countof(const T (&)[N]) { return N; }

const char* const kPages[5] = {"Editing", "Building", "Movement", "Utility", "Aim"};

// ---------------------------------------------------------------------------
// Look / option lists (display order and text from the exe)
// ---------------------------------------------------------------------------
const Palette kPalettes[7] = {
    {"Graphite", {0xff110f0eu, 0xff1a1615u}, {0xff231e1cu, 0xff352e2bu}, 0x7ea9f2u},
    {"Midnight", {0xff170e0au, 0xff241711u}, {0xff312018u, 0xff483227u}, 0xffb486u},
    {"Plum",     {0xff140c12u, 0xff1f131bu}, {0xff2b1b26u, 0xff412b3au}, 0xd09ae9u},
    {"Moss",     {0xff0e110bu, 0xff161a12u}, {0xff1f2419u, 0xff303728u}, 0xa8db98u},
    {"Ember",    {0xff0b0d13u, 0xff12151du}, {0xff191d28u, 0xff272d3du}, 0x5c8affu},
    {"Lagoon",   {0xff131108u, 0xff1d1a0eu}, {0xff292515u, 0xff3f3923u}, 0xd6dc6fu},
    {"Black",    {0xff000000u, 0xff0c0b0bu}, {0xff161414u, 0xff292626u}, 0xeae7e6u},
};

const char* const kBackgrounds[15] = {
    "None", "Aurora", "Silk", "Contours", "Dot field", "Ribbons", "Stars", "Caustics",
    "Infinity", "Glow", "Horizon", "Ink", "Orbits", "Rain", "Tide",
};

const char* const kScaleLabels[6] = {"80%", "90%", "100%", "110%", "125%", "150%"};
const int kScaleValues[6] = {80, 90, 100, 110, 125, 150};

const char* const kHudStyles[6] = {"Liquid", "Glass", "Neon", "Key caps", "Flat", "Text only"};
const char* const kHudColours[4] = {"Accent", "Own colour", "Two colours", "Rainbow"};
const char* const kHudShow[3] = {"Always", "In games", "While running"};
const char* const kHudScopes[2] = {"Switched on", "All macros"};
const char* const kHudOrders[3] = {"Like the menu", "Longest first", "A to Z"};
const char* const kHudMarks[3] = {"Side bar", "Fill", "Highlight"};
const char* const kHudLayouts[4] = {"Left hand", "WASD", "Macro keys", "WASD + macros"};
const char* const kHudEffects[4] = {"Splash", "Rise", "Ripple", "Fade"};
const char* const kHudFrom[3] = {"Only you", "Only macros", "Both"};
const char* const kHudRibbon[2] = {"Plan and real", "One per key"};
const char* const kMouseShow[3] = {"Everything", "Buttons", "Movement"};
const char* const kTuningLimit[9] = {
    "No limit", "60 Hz", "75 Hz", "120 Hz", "144 Hz", "165 Hz", "240 Hz", "360 Hz", "This display",
};
const char* const kTuneFor[3] = {"Speed", "Balance", "Reliability"};
const char* const kLookUse[2] = {"Hold to look", "Hold to select"};
const char* const kInstantModes[3] = {"While held", "Just once", "Keep placing"};
const char* const kWeaponChoices[2] = {"Pickaxe", "Shotgun"};
const char* const kQuickFireModes[2] = {"Stays held", "Clicks again"};
const char* const kDynamicWhere[2] = {"In games", "Everywhere"};
const char* const kEditExtras[4] = {"Reset tiles first", "Equip pickaxe", "Shoot after", "Sprint after"};

// Engine-compatibility "hold" choice lists (0-based; the exe stores choices 1-based in memory).
static const char* const kHoldChoices[2] = {"While held", "Press on/off"};
static const char* const kComboModeChoices[3] = {"While held", "Press on/off", "Just once"};

// NOTE on setting keys: the rebuild engine (engine.cpp) reads the existing keys below, so they
// are kept for compatibility. Where the exe persists a different JSON key it is noted in the
// comment above the setting (e.g. drag "extraHold" = exe "release", prefire "shots"/"wait" =
// exe "count"/"delay", sprint/mantle/crouchpeek/antiaim/weaponpull/fastheal/pickup/combo
// "wait"/"interval"/"after"/"repeat" = exe "delay", combo "hold" = exe "mode").
// Defaults, ranges and steps below come from analysis/dossiers/defaults.md; choice values are
// 0-based here (exe defaults are stored 1-based, so the exe default is converted by -1).

// ---------------------------------------------------------------------------
// Feature settings
// ---------------------------------------------------------------------------
static const SettingDef kDragSettings[] = {
    // Exe defaults: delay 15, minHold 1, extra hold (exe key "release") 0.
    {"delay", "Wait before click", "Time for the edit to open before tiles are selected. Raise it if the first tile is missed.", SetType::IntSlider, 15, 0, 50, 1, nullptr, 0, -1},
    {"minHold", "Shortest click", "Keeps a very quick edit held long enough for the game to notice.", SetType::IntSlider, 1, 0, 50, 1, nullptr, 0, -1},
    {"extraHold", "Extra hold at end", "Keeps selecting a little longer after you let go.", SetType::IntSlider, 0, 0, 50, 1, nullptr, 0, -1},
    // Exe "Look key use" choice (1-based default 1 = Hold to look). kLookUse has 2 entries (header).
    {"look", "Look key use", "Hold to look: no selecting while it is down. Press on/off: one press to look, one to go on. Hold to select: every edit opens without selecting, until you hold the key.", SetType::Choice, 0, 0, 1, 1, kLookUse, 2, -1},
};

static const SettingDef kDoubleSettings[] = {
    // Exe exposes only "interval" (100 ms, 20..150). "hold" is read by the rebuild engine.
    {"interval", "Time between edits", "Pause between one edit and the next. The game may refuse edits that come too fast.", SetType::IntSlider, 100, 20, 150, 1, nullptr, 0, -1},
    {"hold", "Runs", "Hold the key to repeat, or press once to start and again to stop.", SetType::Choice, 0, 0, 1, 1, kHoldChoices, 2, -1},
};

static const SettingDef kSimpleSettings[] = {
    // Exe exposes only "interval" (100 ms, 50..150). "hold" is read by the rebuild engine.
    {"interval", "Time between presses", "Pause between two presses of the edit key.", SetType::IntSlider, 100, 50, 150, 1, nullptr, 0, -1},
    {"hold", "Runs", "Hold the key to repeat, or press once to start and again to stop.", SetType::Choice, 0, 0, 1, 1, kHoldChoices, 2, -1},
};

static const SettingDef kQuickResetSettings[] = {
    // Exe: "delay" = Wait between presses, 20 ms (0..50). Min hold / confirm wait are hidden.
    {"delay", "Wait between presses", "Raise it if the piece stays edited. Lower is faster.", SetType::IntSlider, 20, 0, 50, 1, nullptr, 0, -1},
    // Bit mask: 1 Reset tiles first, 2 Equip pickaxe, 4 Shoot after, 8 Sprint after.
    {"extras", "Extras", "What else happens around this edit: 1 Reset tiles first, 2 Equip pickaxe, 4 Shoot after, 8 Sprint after.", SetType::IntSlider, 0, 0, 15, 1, nullptr, 0, -1},
};

static const SettingDef kAssistSettings[] = {
    {"boost", "Less hand movement", "How much faster you move on the way to a tile. 0 % changes nothing.", SetType::IntSlider, 35, 0, 80, 5, nullptr, 0, -1},
    {"brake", "Slow down on tiles", "How much slower you get at the middle of a tile, once your hand is slowing down. Sweeping on is not held back.", SetType::IntSlider, 40, 0, 70, 5, nullptr, 0, -1},
    {"reach", "Reach", "Tiles further from your crosshair than this are left alone.", SetType::IntSlider, 600, 150, 900, 25, nullptr, 0, -1},
    {"trust", "Trust last build", "How long the last piece you built, or edited again, counts as the one you edit now. After that any piece is possible.", SetType::IntSlider, 1500, 0, 5000, 1, nullptr, 0, -1},
    {"screenDelay", "Screen delay", "Time from moving your mouse to seeing it on the screen. Change it if the outlines trail behind or run ahead while you turn.", SetType::IntSlider, 12, 0, 40, 1, nullptr, 0, -1},
    // Exe colour is a float3 (0.08, 0.6, 0.95); SettingDef has no colour type, so this stays a
    // hue slider nudged to the exe's blue default (~205 degrees).
    {"colour", "Tile colour", "The colour of tiles you have not selected. Change it if you use a colourblind mode. Only the tint counts, not how bright it is.", SetType::IntSlider, 205, 0, 360, 1, nullptr, 0, -1},
    // Exe "view" is two independent toggles, both on by default (bit 1 Show what it sees, bit 2 Skip my character).
    {"view", "Options", "Show what it sees: outlines the tiles it found. Skip my character: ignores the spot where your character stands, which helps with blue skins. Bit 1: Show what it sees, bit 2: Skip my character.", SetType::IntSlider, 3, 0, 3, 1, nullptr, 0, -1},
};

static const SettingDef kInstantSettings[] = {
    // Exe defaults: mode 1 (While held, 1-based) -> 0 here; turbo 40; piece waits 1; pieces all on (mask 15).
    {"mode", "Placement", "While held: holds place as long as the piece key is down. Just once: one placement per press. Keep placing: presses place again and again.", SetType::Choice, 0, 0, 2, 1, kInstantModes, 3, -1},
    {"turbo", "Time between builds", "Only for Keep placing: the pause between two placements.", SetType::IntSlider, 40, 10, 100, 1, nullptr, 0, -1},
    {"wall", "Wait before wall", "Time to switch to the wall before placing. Raise it if the wrong piece is placed.", SetType::IntSlider, 1, 0, 50, 1, nullptr, 0, -1},
    {"stairs", "Wait before stairs", "Time to switch to the stairs before placing. Raise it if the wrong piece is placed.", SetType::IntSlider, 1, 0, 50, 1, nullptr, 0, -1},
    {"floor", "Wait before floor", "Time to switch to the floor before placing. Raise it if the wrong piece is placed.", SetType::IntSlider, 1, 0, 50, 1, nullptr, 0, -1},
    {"cone", "Wait before cone", "Time to switch to the cone before placing. Raise it if the wrong piece is placed.", SetType::IntSlider, 1, 0, 50, 1, nullptr, 0, -1},
    // Exe "pieces" is four toggles (wall/stairs/floor/cone), all on; kept as a 4-bit mask.
    {"pieces", "Pieces", "Which pieces place themselves. The others work as usual. Bit mask: 1 wall, 2 stairs, 4 floor, 8 cone.", SetType::IntSlider, 15, 0, 15, 1, nullptr, 0, -1},
};

static const SettingDef kPrefireSettings[] = {
    // Exe JSON keys are "count" (1..3, default 1) and "delay" (0..150, default 80); the rebuild
    // engine reads "shots" and "wait", so those keys stay.
    {"shots", "Number of shots", "How often it fires before the wall.", SetType::IntSlider, 1, 1, 3, 1, nullptr, 0, -1},
    {"wait", "Wait after shot", "Time between the last shot and the wall. Raise it if the wall comes before the shot.", SetType::IntSlider, 80, 0, 150, 1, nullptr, 0, -1},
};

static const SettingDef kRetakeSettings[] = {
    // Exe: count 1 (1..3) and delay 120 (0..150); the rebuild engine reads "wait" only.
    {"count", "Number of shots", "How often it fires before placing.", SetType::IntSlider, 1, 1, 3, 1, nullptr, 0, -1},
    {"wait", "Wait before placing", "Time for the old wall to disappear. Raise it if yours does not get placed.", SetType::IntSlider, 120, 0, 150, 1, nullptr, 0, -1},
};

static const SettingDef kSprintSettings[] = {
    // Exe key "delay": 30 ms (0..100). The rebuild engine reads "wait".
    {"wait", "Wait before sprint", "Time between your click and the sprint.", SetType::IntSlider, 30, 0, 100, 1, nullptr, 0, -1},
};

static const SettingDef kMantleSettings[] = {
    // Exe key "delay": 150 ms (0..150). "hold" is read by the rebuild engine.
    {"interval", "Time between jumps", "Pause between two jumps.", SetType::IntSlider, 150, 0, 150, 1, nullptr, 0, -1},
    {"hold", "Runs", "Hold the key to repeat, or press once to start and again to stop.", SetType::Choice, 0, 0, 1, 1, kHoldChoices, 2, -1},
};

static const SettingDef kCrouchPeekSettings[] = {
    // Exe: count 2 (1..4), delay 150 (0..150). The rebuild engine reads "interval" for the delay.
    {"count", "Number of crouches", "Two brings you back up where you started.", SetType::IntSlider, 2, 1, 4, 1, nullptr, 0, -1},
    {"interval", "Time between crouches", "Pause between two crouches.", SetType::IntSlider, 150, 0, 150, 1, nullptr, 0, -1},
};

static const SettingDef kAntiAimSettings[] = {
    // Exe key "delay": 150 ms (0..150). The rebuild engine reads "interval".
    {"interval", "Time between crouches", "Pause between two crouches.", SetType::IntSlider, 150, 0, 150, 1, nullptr, 0, -1},
};

static const SettingDef kWeaponPulloutSettings[] = {
    // Exe default weapon 1 (Pickaxe, 1-based) -> 0 here. Exe key "delay": 40 ms (0..100); engine reads "after".
    {"weapon", "Weapon", "What to equip. Set the slot keys on the Keys page.", SetType::Choice, 0, 0, 1, 1, kWeaponChoices, 2, -1},
    {"after", "After edit", "Time between the edit and the switch. Raise it if edits do not confirm.", SetType::IntSlider, 40, 0, 100, 1, nullptr, 0, -1},
};

static const SettingDef kQuickFireSettings[] = {
    // Exe: hold default 1 (While held, 1-based) -> 0 here; click 0 (Stays held); equip 0; shoot 165; pause 1505.
    {"hold", "Runs", "Hold the key to repeat, or press once to start and again to stop.", SetType::Choice, 0, 0, 2, 1, kComboModeChoices, 3, -1},
    {"click", "Stays held / Clicks again", "Stays held through the switch, or lets go and clicks again on the shotgun.", SetType::Choice, 0, 0, 1, 1, kQuickFireModes, 2, -1},
    {"equip", "Wait after pickaxe", "Time for the pickaxe to come out before it swings.", SetType::IntSlider, 0, 0, 100, 1, nullptr, 0, -1},
    {"shoot", "Shotgun click time", "How long left click stays down on the shotgun.", SetType::IntSlider, 165, 0, 200, 1, nullptr, 0, -1},
    {"pause", "Pause", "Pause before the next round. Match it to how fast your shotgun fires.", SetType::IntSlider, 1505, 300, 1600, 1, nullptr, 0, -1},
};

static const SettingDef kFastHealSettings[] = {
    // Exe key "delay": 150 ms (0..150). The rebuild engine reads "wait".
    {"wait", "Wait before healing", "Time for the heal to come out. Raise it if it is not used.", SetType::IntSlider, 150, 0, 150, 1, nullptr, 0, -1},
};

static const SettingDef kPickupSettings[] = {
    // Exe key "delay": 100 ms (0..150). The rebuild engine reads "interval".
    {"interval", "Time between pickups", "Pause between two presses.", SetType::IntSlider, 100, 0, 150, 1, nullptr, 0, -1},
};

static const SettingDef kComboSettings[] = {
    // Exe: speed 100 (50..200, 5); delay/repeat 100 (0..500); mode default 3 (Just once, 1-based) -> 2 here.
    // The exe JSON name for the mode is "mode"; the rebuild engine reads "hold" with 0..2.
    {"hold", "Runs", "Hold the key to repeat, press to start and stop, or play it once per press.", SetType::Choice, 2, 0, 2, 1, kComboModeChoices, 3, -1},
    {"speed", "Playback speed", "100 % is as you recorded it. 200 % is twice as fast.", SetType::IntSlider, 100, 50, 200, 5, nullptr, 0, -1},
    {"repeat", "Time between repeats", "Pause before it plays again, when it repeats.", SetType::IntSlider, 100, 0, 500, 1, nullptr, 0, -1},
};

static const SettingDef kDynamicSettings[] = {
    {"strength", "Correction strength", "How much of the measured error is corrected. 0 % changes nothing.", SetType::IntSlider, 80, 0, 150, 5, nullptr, 0, -1},
    {"where", "Works", "In games means: while the mouse cursor is hidden.", SetType::Choice, 0, 0, 1, 1, kDynamicWhere, 2, -1},
    // Exe "options" is four independent toggles, all off by default; kept as a 4-bit mask
    // (1 By speed too, 2 Same both ways, 4 Overall speed, 8 Hand tilt) because SettingDef has no multi-toggle type.
    {"options", "Corrects", "By speed too: fast and slow moves apart. Same both ways: left and right alike. Overall speed: your average miss too. Hand tilt: straightens slanted swipes. Bit mask: 1 By speed too, 2 Same both ways, 4 Overall speed, 8 Hand tilt.", SetType::IntSlider, 0, 0, 15, 1, nullptr, 0, -1},
    {"vertical", "Up/down speed", "Vertical movement compared to horizontal. 100 % leaves it alone.", SetType::IntSlider, 100, 50, 150, 1, nullptr, 0, -1},
    {"multiplier", "Mouse speed", "Speeds up or slows down all movement. 100 % leaves it alone.", SetType::IntSlider, 100, 50, 150, 1, nullptr, 0, -1},
    {"dpi", "Mouse DPI", "The DPI your mouse is set to. Used to turn counts into real distance.", SetType::IntSlider, 800, 200, 6400, 50, nullptr, 0, -1},
    {"turn", "Full turn distance", "How far you move the mouse for a full 360 in your game. Measure finds it for you.", SetType::IntSlider, 35, 8, 120, 1, nullptr, 0, -1},
    // Exe JSON key is "learn"; default off. The rebuild engine does not read it yet.
    {"learn", "Keep learning", "Learns from how you really aim, so you do not have to calibrate again.", SetType::Toggle, 0, 0, 1, 1, nullptr, 0, -1},
};

// ---------------------------------------------------------------------------
// 19 macros, in menu order. Note: the exe's own feature id strings for four of these are
// "instabuild" (Instant build), "clicksprint" (Click sprint) and "pullout" (Weapon Pullout);
// the rebuild ids stay "instant", "sprint" and "weaponpull" for config compatibility.
// ---------------------------------------------------------------------------
const FeatureDef kFeatures[] = {
    {"drag", "Editing", "Drag edit", "Hold to select tiles, release to finish.",
     "Hold your edit key, sweep over the tiles, let go. While you hold it, the look key lets go of the tiles so you can turn and move freely.", 0, kDragSettings, countof(kDragSettings)},
    {"single", "Editing", "Single edit", "One edit, tile and confirm per press.",
     "One press opens the edit, takes the tile you aim at and confirms. Give it its own key to use it next to another edit mode.", 27, nullptr, 0},
    {"double", "Editing", "Double edit", "Repeats the whole edit while held.",
     "Opens and closes the same tile over and over. Give it its own key to use it next to another edit mode.", 28, kDoubleSettings, countof(kDoubleSettings)},
    {"simple", "Editing", "Simple edit", "Repeats only the edit key while held.",
     "Only presses the edit key again and again; you select the tiles yourself. Give it its own key to use it next to another edit mode.", 29, kSimpleSettings, countof(kSimpleSettings)},
    {"quickreset", "Editing", "Quick reset", "Closes an edited piece in one press.",
     "Aim at a piece you edited and press once: it opens the edit, puts every tile back and confirms. Works next to any edit mode, but not while you hold a drag edit.", 30, kQuickResetSettings, countof(kQuickResetSettings)},
    {"assist", "Editing", "Edit assist", "Less mouse movement from tile to tile. For practice.",
     "While you hold a drag edit it looks for the tiles on your screen and speeds your mouse up towards the nearest one in your way. It only scales your own movement. For Creative and practice: games may not allow it.", -1, kAssistSettings, countof(kAssistSettings)},
    {"instant", "Building", "Instant build", "Places a piece as soon as you select it.",
     "Pressing a piece key also places it, so you never have to click.", -1, kInstantSettings, countof(kInstantSettings)},
    {"prefire", "Building", "Prefire", "Shoot, then select and place a wall.",
     "For peeking: one press fires and covers you with a wall right after.", 11, kPrefireSettings, countof(kPrefireSettings)},
    {"retake", "Building", "Wall Retake", "Shoot, switch to Wall, then place it.",
     "For taking a wall that is almost broken: the shot breaks it, and yours goes up in its place.", 12, kRetakeSettings, countof(kRetakeSettings)},
    {"sprint", "Movement", "Click sprint", "Tap Sprint after a physical left-click.",
     "Gets you running again after every shot.", -1, kSprintSettings, countof(kSprintSettings)},
    {"mantle", "Movement", "Zenn Mantle", "Hold the trigger to repeat Jump presses.",
     "Keeps pressing jump, so you climb a ledge the moment you reach it.", 13, kMantleSettings, countof(kMantleSettings)},
    {"crouchpeek", "Movement", "Crouch Peek", "On left-click release, tap Crouch twice.",
     "Ducks right after you shoot.", -1, kCrouchPeekSettings, countof(kCrouchPeekSettings)},
    {"antiaim", "Movement", "Anti Aim", "Hold your Crouch key to repeat crouch presses.",
     "Moves your head up and down, which makes you harder to hit.", 22, kAntiAimSettings, countof(kAntiAimSettings)},
    {"weaponpull", "Utility", "Weapon Pullout", "Equip after Drag, Single or Double Edit finishes selecting.",
     "Equips a weapon when an edit finishes.", -1, kWeaponPulloutSettings, countof(kWeaponPulloutSettings)},
    {"quickfire", "Utility", "Quick Fire", "Pickaxe, hold Fire, then switch to the shotgun.",
     "Swings the pickaxe, then snaps to the shotgun.", 14, kQuickFireSettings, countof(kQuickFireSettings)},
    {"fastheal", "Utility", "Fast Heal", "Select your heal slot, wait, then use it once.",
     "Selects your heal slot and uses it.", 15, kFastHealSettings, countof(kFastHealSettings)},
    {"pickup", "Utility", "Pickup", "Hold the trigger to repeat your Interact key.",
     "Grabs loot as you walk over it.", 16, kPickupSettings, countof(kPickupSettings)},
    {"combo", "Utility", "Own Combo", "Play back the keys you recorded.",
     "For anything the other macros do not cover. Record it once, then play it with one key.", 17, kComboSettings, countof(kComboSettings)},
    {"dynamic", "Aim", "Dynamic sensitivity", "Evens out your aim in every direction.",
     "Corrects the directions you over- or undershoot in. Calibrate first, then compare to see if it helps you.", 24, kDynamicSettings, countof(kDynamicSettings)},
};
const int kFeatureCount = countof(kFeatures);

int FindFeature(const char* id) {
  if (!id) return -1;
  for (int i = 0; i < kFeatureCount; ++i) {
    if (std::strcmp(kFeatures[i].id, id) == 0) return i;
  }
  return -1;
}

// ---------------------------------------------------------------------------
// Main menu commands (exe strings, home list order)
// ---------------------------------------------------------------------------
const char* const kMenuCommands[10][2] = {
    {"Start or stop macros", "Action"},
    {"Switch view", "Action"},
    {"Open settings", "Action"},
    {"Tutorial", "Your keys and every macro, step by step"},
    {"Automatic tuning", "Frame rate, ping, display"},
    {"Calibrate aim", "Action"},
    {"Compare aim with and without", "Action"},
    {"Show keys", "Action"},
    {"Visuals", "Watermark, list, keystrokes, mouse"},
    {"Move visuals on screen", "Action"},
};

// ---------------------------------------------------------------------------
// Tutorial (welcome, start/stop, tab tour, tips, final card, macro lessons)
// ---------------------------------------------------------------------------
const char* const kTutorialPartNames[4] = {"Your keys", "Start and stop", "The macros", "Finding your way"};

const TutorialCard kTutorialCards[] = {
    {"Welcome to Infinity!",
     "Let's set it up together. It is easy, and you only do it once.\nYou learn the two keys that control this app.\nYou tell us which keys you use in Fortnite.\nWe show you every macro. You pick the ones you want."},
    {"First: your Fortnite keys",
     "A macro presses keys for you. So it must know which keys you use in Fortnite.\nYou press that key on your keyboard or mouse. That's all.\nWe ask for one key at a time.\nDon't know your keys? Open Fortnite, go to Settings, and look at your keyboard controls. You can switch to Fortnite at any time. This window waits for you."},
    {"This key turns your macros ON and OFF",
     "In the game: press it once and your macros are ON. Press it again and they are OFF.\nThey are always OFF when you start this app.\nSomething goes wrong? Press F12. That stops everything."},
    {"This key hides and shows this window",
     "Your macros rest while this window is open. Hide it to play."},
    {"The Editing tab", "Macros that help you edit your walls, floors, stairs and cones. We go through them one by one, and you choose which ones you want."},
    {"The Building tab", "Macros that help you build faster."},
    {"The Movement tab", "Macros that jump, sprint and crouch for you."},
    {"The Utility tab", "Handy extras: weapons, heals and loot."},
    {"The Aim tab", "This does not press any keys. It makes your mouse more even, so you miss less."},
    {"The Keys tab", "All your keys on one page. Changed a key in Fortnite? Change it here too: click it, then press the new key. Red means that two things use the same key."},
    {"Every macro has settings", "Click on a macro to open it. If a macro misses a step in the game, make its waiting times a little longer. Not sure what something does? Rest your mouse on it."},
    {"The main menu", "Click Infinity for everything else: colours, profiles, visuals over the game, and this tutorial if you want to see it again."},
    {"Search", "Cannot find something? Click here and type its name."},
    {"Another view", "Shows all tabs next to each other. Click it again to come back."},
    {"You are ready to play!",
     "Press %s to turn your macros on. Press it again to turn them off.\nPress %s to hide this window.\nOpen Fortnite. In its video settings, choose Windowed Fullscreen.\nTry them in Creative first, where nobody shoots at you.\nGood to know: Epic does not approve of macro apps. You use this at your own risk. To see this tutorial again, click Infinity at the top left, then Tutorial."},
    // 20 macro lesson cards (description + how to use it)
    {"Drag edit", "Makes editing easy. It selects the tiles for you while you move your mouse over them. Hold %s, move over the tiles, then let go. Done!"},
    {"Single edit", "Does a whole edit with one press: it opens the edit, takes the tile you look at and confirms. Look at a tile and press %s once."},
    {"Double edit", "Edits the same tile again and again, very fast. Look at a tile and hold %s. Let go to stop."},
    {"Simple edit", "Presses your edit key again and again. You still select the tiles yourself. Hold %s. Let go to stop."},
    {"Quick reset", "Closes a piece that you edited open. Look at the piece and press %s once."},
    {"Edit assist", "Speeds up your mouse on the way to the next tile, so your hand moves less. For practice in Creative: games may not allow it. It is off again every time you start the app. Use Drag edit. It works by itself while you hold %s."},
    {"Instant build", "Builds a piece the moment you press its key. You do not have to click. Press your wall, floor, stairs or cone key."},
    {"Prefire", "Shoots, then puts a wall in front of you. Aim at someone and press %s once."},
    {"Wall Retake", "Shoots a wall that is almost broken, then puts your own wall in its place. Look at the weak wall and press %s once."},
    {"Click sprint", "Makes you sprint again after every shot. Just shoot with left click. It works by itself."},
    {"Zenn Mantle", "Keeps jumping for you, so you climb a ledge as soon as you reach it. Run at a ledge and hold %s."},
    {"Crouch Peek", "Makes you duck right after you shoot. Just shoot. When you let go of left click, you duck."},
    {"Anti Aim", "Makes you duck up and down quickly, so you are harder to hit. Hold your crouch key: %s."},
    {"Weapon Pullout", "Takes out your pickaxe or your shotgun after every edit. You pick which one in its settings. Just edit. It works by itself."},
    {"Quick Fire", "Swings your pickaxe, then quickly switches to your shotgun and shoots. Aim at someone and hold %s."},
    {"Fast Heal", "Takes out your heals and uses them, with one key. Press %s once."},
    {"Pickup", "Picks up items for you while you walk over them. Hold %s and walk over the loot."},
    {"Own Combo", "Remembers keys that you press, and presses them again for you. For your own tricks. First record it: after this tutorial, open Own combo, click Record, press your keys, then press Escape."},
    {"Dynamic sensitivity", "Helps when you often move your mouse too far, or not far enough. It has to measure your aim first. After this tutorial, open the Aim tab and click Calibrate. It takes about two minutes."},
    {"Keep learning", "Keeps measuring your aim while you play, so you do not have to calibrate again. Just play. It works by itself."},
};
const int kTutorialCardCount = countof(kTutorialCards);

} // namespace app
