#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <cmath>
#include <cstdio>
#include <string>
#include <windows.h>
#include <GL/gl.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <vector>
#include "nucleo/enganche.hpp"
#include "secciones/apariencia.hpp"
#include "secciones/nivel.hpp"
#include "secciones/vista.hpp"
#include "nucleo/estado.hpp"
#include "secciones/variables.hpp"
#include "interfaz/ui.hpp"
#include "macros/macros.hpp"
#include "interfaz/teclas.hpp"
#include "interfaz/etiquetas.hpp"
#include "secciones/trayectoria.hpp"
#include "secciones/accesos.hpp"
#include "secciones/extras.hpp"
#include "secciones/detalles.hpp"
#include "secciones/grabador.hpp"
#include "secciones/sonidos.hpp"
#include "nucleo/registro.hpp"

namespace {

    struct Option {
        const char* name;
        bool cheat;
        bool settings;
        bool checked;
    };

    struct Window {
        const char* name;
        ui::Vec position;
        ui::Vec size;
        std::vector<Option> options;
    };

#include "opciones.inc"

    using SwapFn = BOOL(WINAPI*)(HDC);
    SwapFn originalSwap;
    WNDPROC originalProc;
    bool ready = false;
    bool open = false;
    bool behind = false;
    char search[64] = "";
    bool arrowsShown = false;
    bool jukeboxOpen = false;
    bool iconShown = false;
    ui::Vec iconPlace;
    float iconRadius = 0.f;
    ui::Vec arrowArea[2];
    float arrowSize = 0.f;

    const char* tr(const char* english) {
        static const std::pair<const char*, const char*> words[] = {
#include "idioma.inc"
        };
        for (const auto& [from, to] : words)
            if (std::strcmp(from, english) == 0) return to;
        return english;
    }

    std::string label(const char* english) {
        return std::string(tr(english)) + "###" + english;
    }

    constexpr ui::Rgba gold{0.70f, 0.58f, 0.36f, 1.f};
    float scale = 1.f;
    float baseScale = 1.f;

    ui::Rgba tone(const float* color, float toward = 0.f, float amount = 0.f, float alpha = 1.f) {
        return {color[0] + (toward - color[0]) * amount, color[1] + (toward - color[1]) * amount,
                color[2] + (toward - color[2]) * amount, alpha};
    }

    ui::Theme theme() {
        return {tone(mio::themeBackground, 0.f, 0.f, 0.93f),
                tone(mio::themeBackground),
                tone(mio::themeText),
                {0.45f, 0.50f, 0.55f, 1.f},
                tone(mio::themeFrame),
                tone(mio::themeFrame, 1.f, 0.09f),
                tone(mio::themeFrame, 0.f, 0.22f),
                tone(mio::themeAccent),
                tone(mio::themeAccent),
                tone(mio::themeAccent, 1.f, 0.2f),
                tone(mio::themeAccent, 0.f, 0.18f),
                tone(mio::themeBackground)};
    }

    bool matches(const char* option) {
        if (!search[0]) return true;
        return ui::matches(search, option) || ui::matches(search, tr(option));
    }

    const char* description(const char* english) {
        static const std::pair<const char*, const char*> texts[] = {
#include "descripciones.inc"
        };
        for (const auto& [name, text] : texts)
            if (std::strcmp(name, english) == 0) return text;
        return nullptr;
    }

    void tooltip(const char* english, bool working) {
        if (!ui::itemHovered()) return;
        const char* text = english ? description(english) : nullptr;
        if (!text && working) return;
        ui::beginTooltip(280.f * scale);
        if (text) ui::text(text);
        if (!working) ui::textDisabled("Todav\u00eda no funciona");
        ui::endTooltip();
    }

    void pending(const char* english = nullptr) {
        tooltip(english, false);
    }

    std::string section = "Mio Settings";

    bool begin(const char* name, ui::Vec position, ui::Vec size) {
        if (mio::menuLayout == 0)
            return ui::window(name, tr(name), {position.x * baseScale, position.y * baseScale}, {size.x * scale, size.y * scale});
        if (section != name) return false;
        const bool side = mio::menuLayout == 1;
        const std::string id = std::string(name) + (side ? "#lateral" : "#pestanas");
        const ui::Vec at = side ? ui::Vec{200.f, 10.f} : ui::Vec{10.f, 210.f};
        return ui::window(id.c_str(), tr(name), {at.x * scale, at.y * scale}, {430.f * scale, 560.f * scale});
    }

    bool button(const char* english, float width = -1.f) {
        return ui::button(label(english).c_str(), width);
    }

    void stub(const char* english, float width = -1.f) {
        button(english, width);
        pending(english);
    }

    void check(const char* english, bool checked = false) {
        bool value = checked;
        ui::checkbox(label(english).c_str(), &value);
        pending(english);
    }

    std::atomic<bool>* flag(const char* name) {
        const std::pair<const char*, std::atomic<bool>*> flags[] = {
            {"Noclip", &mio::noclip},
            {"Show Spam Comments", &mio::showSpamComments},
            {"Unlock Paths", &mio::unlockPaths},
            {"Mute Audio On Death", &mio::muteDeathAudio},
            {"Mute Level SFX", &mio::muteLevelSfx},
            {"Mute Rewards SFX", &mio::muteRewards},
            {"No End Shake", &mio::noEndShake},
            {"No Music Fade Out", &mio::noMusicFadeOut},
            {"No Platformer Squish", &mio::noSquish},
            {"No Spider Dash", &mio::noSpiderDash},
            {"No Vehicle Particles", &mio::noVehicleParticles},
            {"Show Total Attempts", &mio::showTotalAttempts},
            {"Transition Speed", &mio::transitionSpeed},
            {"Transparent Lists", &mio::transparentLists},
            {"All Passable", &mio::allPassable},
            {"Confirm Full Reset", &mio::confirmFullReset},
            {"Confirm Practice", &mio::confirmPractice},
            {"Confirm Restart", &mio::confirmRestart},
            {"Freeze Attempts", &mio::freezeAttempts},
            {"Instant Mirror", &mio::instantMirror},
            {"No Checkpoint Delay", &mio::noCheckpointDelay},
            {"Stop Triggers On Death", &mio::stopOnDeath},
            {"Zero Percent Practice", &mio::zeroPractice},
            {"Reset Percent On Save", &mio::resetPercentOnSave},
            {"Always Trail", &mio::alwaysTrail},
            {"Force Ghost Trail", &mio::forceGhost},
            {"No Ghost Trail", &mio::noGhost},
            {"No Trail", &mio::noTrail},
            {"No Wave Trail Behind", &mio::noTrailBehindWave},
            {"Solid Wave Trail", &mio::solidWave},
            {"Wave Trail On Death", &mio::waveOnDeath},
            {"Lock Cursor", &mio::lockCursor},
            {"Click Teleport", &mio::clickTeleport},
            {"Pause Countdown", &mio::pauseCountdown},
            {"Random Seed", &mio::randomSeed},
            {"Show Taps", &mio::showTaps},
            {"Always Show Coins", &mio::showCoins},
            {"Legacy Pulse", &mio::legacyPulse},
            {"Legacy Reverse Physics", &mio::legacyReverse},
            {"Show Triggers", &mio::showTriggers},
            {"Ball Rotation", &mio::ballRotation},
            {"Compact Editor Levels", &mio::compactEditor},
            {"Compact Profile Comments", &mio::compactComments},
            {"Custom Wave Trail", &mio::customWave},
            {"Legacy Trail", &mio::legacyTrail},
            {"Match Label Fonts", &mio::matchFonts},
            {"No Do Not Flip", &mio::noDoNotFlip},
            {"Default Song Bypass", &mio::songBypass},
            {"Editor Wave Trail", &mio::editorWave},
            {"Hide Triggers", &mio::hideTriggers},
            {"Internal Recorder", &mio::recording},
            {"Click Sounds", &mio::clickSounds},
            {"FPS Bypass", &mio::fpsBypass},
            {"TPS Bypass", &mio::tpsBypass},
            {"Speedhack", &mio::speedhack},
            {"Pitch Shift", &mio::pitchShift},
            {"Lock Delta Enabled", &mio::lockDelta},
            {"Speedhack Audio", &mio::audioSpeed},
            {"Sync With Speedhack", &mio::audioSync},
            {"Real Time (Lock Delta)", &mio::realTime},
            {"Sync TPS with Lock DT", &mio::syncTps},
            {"Vertical Sync", &mio::verticalSync},
            {"No Death Effect", &mio::noDeathEffect},
            {"No Respawn Blink", &mio::noRespawnBlink},
            {"No Transition Old", &mio::noTransition},
            {"Unlock Icons", &mio::unlockIcons},
            {"Practice Music", &mio::practiceMusic},
            {"Safe Mode", &mio::safeMode},
            {"Free Window Resize", &mio::freeResize},
            {"Allow Low Volume", &mio::lowVolume},
            {"Character Filter", &mio::characterFilter},
            {"Checkpoint Limit", &mio::checkpointLimit},
            {"Main Levels", &mio::mainLevels},
            {"Music Customizer", &mio::musicCustomizer},
            {"Pause Buffering", &mio::pauseBuffering},
            {"Slider Limit", &mio::sliderLimit},
            {"Text Length", &mio::textLength},
            {"Treasure Room", &mio::treasureRoom},
            {"Unlock Shops", &mio::unlockShops},
            {"Unlock Vaults", &mio::unlockVaults},
            {"Hide Pause Button", &mio::hidePauseButton},
            {"Hide Pause Menu", &mio::hidePauseMenu},
            {"No Circles", &mio::noCircles},
            {"No Effect Circles", &mio::noEffectCircles},
            {"No Orb Ring", &mio::noOrbRing},
            {"No Portal Circle", &mio::noPortalCircle},
            {"No Exit Dual Effect", &mio::noExitDual},
            {"Hide Achievements", &mio::hideAchievements},
            {"No Shaders", &mio::noShaders},
            {"No Particles", &mio::noParticles},
            {"No Particles Classic", &mio::noParticlesClassic},
            {"Custom DSP Pulse", &mio::dspPulse},
            {"No Short Numbers", &mio::noShortNumbers},
            {"Hide Player", &mio::hidePlayer},
            {"Hide Complete Window", &mio::hideComplete},
            {"No New Best Popup", &mio::noNewBest},
            {"No Dash Fire", &mio::noDashFire},
            {"No Robot Fire", &mio::noRobotFire},
            {"No Death Markers", &mio::noDeathMarkers},
            {"No Camera Zoom", &mio::noCameraZoom},
            {"No Camera Move", &mio::noCameraMove},
            {"No Mirror", &mio::noMirror},
            {"No Portal Lighting", &mio::noPortalLighting},
            {"No Background Flash", &mio::noBackgroundFlash},
            {"No Glow", &mio::noGlow},
            {"Accident \"The Tower\" Click", &mio::towerGuard},
            {"Fast Level Complete", &mio::fastComplete},
            {"Anti Kick Bypass", &mio::antiKick},
            {"Auto Practice Mode", &mio::autoPractice},
            {"Auto LDM", &mio::autoLdm},
            {"Auto Disable Shake", &mio::autoDisableShake},
            {"Ignore ESC", &mio::ignoreEsc},
            {"Force Platformer", &mio::forcePlatformer},
            {"Respawn Time", &mio::respawnTime},
            {"Jump Hack", &mio::jumpHack},
            {"Instant Complete", &mio::instantComplete},
            {"Auto Safe Mode", &mio::autoSafeMode},
            {"Confirm Exit", &mio::confirmExitEnabled},
            {"Auto Kill", &mio::autoKill},
            {"Autoclicker", &mio::autoClicker},
            {"Dual Clicks", &mio::dualClicks},
            {"Frame Stepper", &mio::frameStepper},
            {"Shipcopter", &mio::shipcopter},
            {"Cheat Indicator", &mio::cheatIndicator},
            {"Auto Pickup Coins", &mio::autoPickupCoins},
            {"Coins In Practice", &mio::coinsInPractice},
            {"Menu Gameplay", &mio::menuGameplay},
            {"Pause During Complete", &mio::pauseDuringComplete},
            {"Startpos Switcher", &mio::startPosSwitcher},
            {"Show Hitboxes", &mio::showHitboxes},
            {"Hitbox Multiplier", &mio::hitboxMultiplier},
            {"Auto Deafen", &mio::autoDeafen},
            {"Smart Startpos", &mio::smartStartPos},
            {"Practice Fix", &mio::practiceFix},
            {"Reverb Effect", &mio::reverbEffect},
            {"Auto Song Download", &mio::autoSongDownload},
            {"All Modes Platformer", &mio::allModesPlatformer},
            {"Copy Hack", &mio::copyHack},
            {"Custom Object Bypass", &mio::customObjectBypass},
            {"Free Scroll", &mio::freeScroll},
            {"Hide UI", &mio::hideEditorUi},
            {"No (C) Mark", &mio::noCopyMark},
            {"Verify Hack", &mio::verifyHack},
            {"Zoom Bypass", &mio::zoomBypass},
            {"Layout Mode", &mio::layoutMode},
            {"Smooth Editor Trail", &mio::smoothEditorTrail},
            {"Playtest Zoom Bypass", &mio::playtestZoom},
            {"Toolbox Button Bypass", &mio::toolboxBypass},
            {"Respawn Lag Fix", &mio::respawnLagFix},
            {"Show Trajectory", &mio::showTrajectory},
            {"Click Between Frames", &mio::clickBetweenFrames},
            {"Frame Extrapolation", &mio::frameExtrapolation},
            {"Level Edit", &mio::levelEdit},
            {"Editor Extension", &mio::editorExtension},
            {"Macro Buff", &mio::macroBuff},
            {"Fast Chest Open", &mio::fastChest},
        };
        for (const auto& [option, value] : flags)
            if (std::strcmp(option, name) == 0) return value;
        return nullptr;
    }

    void noclipSettings() {
        ui::checkbox("Jugador 1", &mio::noclipPlayer1);
        ui::checkbox("Jugador 2", &mio::noclipPlayer2);
        ui::checkbox("Tinte al morir", &mio::tintOnDeath);
        ui::color("Color", mio::tintColor);
        ui::nextWidth(150.f * scale);
        ui::drag("##opacidad", mio::tintOpacity, 1.f, 0.f, 100.f, "Opacidad %.0f%%");
        ui::nextWidth(150.f * scale);
        ui::drag("##desvanecer", mio::tintFade, 0.05f, 0.f, 1000000000.f, "Desvanecer %.2fs");
        ui::checkbox("L\u00edmite de precisi\u00f3n", &mio::noclipAccuracyOn);
        ui::nextWidth(150.f * scale);
        ui::drag("##precision", mio::noclipAccuracyLimit, 0.1f, 0.f, 100.f, "%.2f%%");
        ui::checkbox("L\u00edmite de muertes", &mio::noclipDeathOn);
        ui::nextWidth(150.f * scale);
        ui::drag("##muertes", mio::noclipDeathLimit, 1, 1, 1000000000, "%d muertes");
    }

    void slider(const char* id, float& value, float step, float low, float high, const char* format) {
        ui::nextWidth(150.f * scale);
        ui::drag(id, value, step, low, high, format);
    }

    void counter(const char* id, int& value, int low, int high, const char* format) {
        ui::nextWidth(150.f * scale);
        ui::drag(id, value, 0.1f, low, high, format);
    }

    void choice(const char* id, int& value, const char* options) {
        ui::nextWidth(150.f * scale);
        ui::combo(id, value, options);
    }

    struct Panel {
        const char* name;
        void (*draw)();
    };

    constexpr Panel panels[] = {
        {"Noclip", noclipSettings},
        {"Free Window Resize", [] { ui::checkbox("Maximizar al iniciar", &mio::maximizeOnStart); }},
        {"Custom DSP Pulse", [] { slider("##fuerza", mio::dspStrength, 1.f, 0.f, 1000000000.f, "Fuerza %.0f%%"); }},
        {"Accurate Percentage", [] {
            counter("##decimales", mio::accurateDecimals, 0, 1000000000, "%d decimales");
            ui::checkbox("Minutos en plataforma", &mio::showMinutes);
        }},
        {"Fast Level Complete", [] { slider("##velocidad", mio::completeSpeed, 0.1f, 1.5f, 1000000000.f, "Velocidad %.1fx"); }},
        {"No Particles", [] { ui::checkbox("Solo dentro de niveles", &mio::particlesOnlyInLevel); }},
        {"Auto Deafen", [] {
            slider("##ensordecer", mio::deafenPercent, 0.5f, 0.f, 100.f, "%.1f%%");
            ui::text("Env\u00eda Ctrl+Shift+D");
        }},
        {"Auto Kill", [] {
            ui::checkbox("Por porcentaje", &mio::autoKillByPercent);
            slider("##porcentaje", mio::autoKillPercent, 0.5f, 0.f, 100.f, "%.1f%%");
            ui::checkbox("Por tiempo", &mio::autoKillByTime);
            slider("##tiempo_muerte", mio::autoKillTime, 0.5f, 0.f, 1000000000.f, "%.1f s");
        }},
        {"Safe Mode", [] {
            ui::checkbox("No sumar intentos", &mio::safeFreezeAttempts);
            ui::checkbox("No sumar saltos", &mio::safeFreezeJumps);
            ui::checkbox("Avisar al entrar", &mio::safeWarn);
        }},
        {"No Short Numbers", [] { ui::checkbox("Separar miles", &mio::shortThousands); }},
        {"Autoclicker", [] {
            counter("##pulsado", mio::clickHoldSteps, 1, 1000000000, "Presionado %d pasos");
            counter("##suelto", mio::clickReleaseSteps, 1, 1000000000, "Suelto %d pasos");
            ui::checkbox("Jugador 1", &mio::clickPlayer1);
            ui::checkbox("Jugador 2", &mio::clickPlayer2);
        }},
        {"Cheat Indicator", [] {
            slider("##tamano", mio::indicatorSize, 0.2f, 1.f, 1000000000.f, "Tama\xC3\xB1o %.0f");
            slider("##visibilidad", mio::indicatorOpacity, 1.f, 10.f, 100.f, "Opacidad %.0f%%");
            ui::checkbox("Solo con trampas", &mio::onlyCheating);
            choice("##esquina", mio::indicatorCorner, "Arriba izquierda\0Arriba derecha\0Abajo izquierda\0Abajo derecha\0");
        }},
        {"Dual Clicks", [] { ui::checkbox("Jugador 2 invertido", &mio::dualInvert); }},
        {"Frame Stepper", [] {
            ui::text("La tecla se cambia en Teclas");
            ui::checkbox("Mantener para avanzar", &mio::stepHold);
            slider("##paso_espera", mio::stepDelay, 0.01f, 0.f, 1000000000.f, "Espera %.2f s");
            counter("##paso_ritmo", mio::stepSpeed, 0, 1000000000, "Cada %d cuadros");
        }},
        {"Hitbox Multiplier", [] {
            slider("##solidos", mio::hitboxSolid, 0.01f, 0.01f, 1000000000.f, "Bloques %.2fx");
            slider("##peligros", mio::hitboxHazard, 0.01f, 0.01f, 1000000000.f, "Peligros %.2fx");
            ui::text("Se aplica al entrar al nivel");
        }},
        {"Respawn Lag Fix", [] { counter("##retardo", mio::respawnLagFrames, 1, 1000000000, "Retardo: %d fotogramas"); }},
        {"Respawn Time", [] { slider("##reaparicion", mio::respawnSeconds, 0.05f, 0.f, 1000000000.f, "%.2f s"); }},
        {"Reverb Effect", [] { choice("##tipo", mio::reverbPreset, "Sala\0Auditorio\0Cueva\0"); }},
        {"Show Hitboxes", [] {
            slider("##grosor", mio::boxThickness, 0.05f, 0.1f, 1000000000.f, "Grosor %.1f");
            slider("##relleno", mio::boxFill, 1.f, 0.f, 100.f, "Relleno %.0f%%");
            ui::checkbox("Mostrar jugador", &mio::boxPlayer);
            ui::checkbox("Tambi\u00e9n en el editor", &mio::boxEditor);
            ui::checkbox("Solo al morir", &mio::boxOnlyDeath);
            ui::checkbox("Colores propios", &mio::boxCustom);
            ui::color("Bloques", mio::boxColors[0]);
            ui::color("Peligros", mio::boxColors[1]);
            ui::color("Otros", mio::boxColors[2]);
            ui::color("Jugador", mio::boxColors[3]);
            ui::color("Atravesables", mio::boxColors[4]);
            ui::color("Disparadores", mio::boxColors[5]);
            ui::color("Centro del jugador", mio::boxColors[6]);
            ui::color("Caja girada", mio::boxColors[7]);
            ui::checkbox("Distinguir atravesables", &mio::boxPassable);
            ui::checkbox("Mostrar disparadores", &mio::boxTriggers);
            ui::checkbox("Centro del jugador##caja", &mio::boxInner);
            ui::checkbox("Caja girada##caja", &mio::boxRotated);
            ui::checkbox("Rastro", &mio::boxTrail);
            counter("##rastro", mio::boxTrailLength, 1, 1000000000, "Largo: %d");
            ui::checkbox("Al morir, solo lo que mat\xC3\xB3", &mio::boxCulprit);
        }},
        {"Show Trajectory", [] { counter("##pasos", mio::trajectorySteps, 1, 1000000000, "Largo: %d pasos"); }},
        {"Transition Speed", [] { slider("##transicion", mio::transitionValue, 0.05f, 0.f, 1000000000.f, "%.2f s"); }},
        {"Confirm Practice", [] { ui::checkbox("Confirmar al salir", &mio::confirmExitPractice); }},
        {"Stop Triggers On Death", [] { ui::checkbox("En plataformas", &mio::stopOnDeathPlatformer); }},
        {"Wave Trail On Death", [] { ui::checkbox("Mantener siempre", &mio::wavePersist); }},
        {"Pause Countdown", [] { slider("##cuenta", mio::pauseSeconds, 0.1f, 0.f, 1000000000.f, "%.1f s"); }},
        {"Random Seed", [] {
            counter("##semilla", mio::seedValue, 0, 1000000000, "Semilla: %d");
            ui::checkbox("Fija en cada paso", &mio::seedConstant);
        }},
        {"Show Taps", [] {
            slider("##toque", mio::tapScale, 0.01f, 0.01f, 1000000000.f, "Tama\u00f1o %.2f");
            counter("##toque_opacidad", mio::tapOpacity, 1, 100, "Opacidad %d%%");
            ui::color("Color", mio::tapColor);
            ui::checkbox("Relleno", &mio::tapFill);
            counter("##toque_borde", mio::tapStroke, 0, 1000000000, "Borde %d");
        }},
        {"Legacy Pulse", [] {
            ui::checkbox("Fijar FPS", &mio::legacyPulseFixed);
            slider("##pulso_fps", mio::legacyPulseRate, 1.f, 1.f, 1000000000.f, "%.0f FPS");
        }},
        {"Legacy Trail", [] { counter("##puntos", mio::trailPoints, 2, 1000000000, "Puntos: %d"); }},
        {"Ball Rotation", [] { ui::checkbox("Variante", &mio::ballVariation); }},
        {"Custom Wave Trail", [] {
            ui::checkbox("Pulso", &mio::wavePulse);
            slider("##onda_escala", mio::waveScale, 0.01f, 0.f, 1000000000.f, "Tama\u00f1o %.2f");
            ui::checkbox("Arco\u00edris", &mio::waveRainbow);
            slider("##onda_velocidad", mio::waveSpeed, 0.01f, 0.f, 1000000000.f, "Velocidad %.2f");
            slider("##onda_saturacion", mio::waveSaturation, 1.f, 0.f, 100.f, "Saturaci\u00f3n %.0f");
            slider("##onda_brillo", mio::waveValue, 1.f, 0.f, 100.f, "Brillo %.0f");
            ui::checkbox("Color propio", &mio::waveOwnColor);
            ui::color("Color", mio::waveColor);
            ui::checkbox("Borde", &mio::waveOutline);
            slider("##onda_grosor", mio::waveStroke, 0.1f, 0.f, 1000000000.f, "Grosor %.2f");
            counter("##onda_difuminado", mio::waveBlur, 0, 1000000000, "Difuminado %d");
            ui::color("Color del borde", mio::waveOutlineColor);
        }},
        {"Internal Recorder", [] {
            static const char* const codecs[] = {"H.264 (NVIDIA)", "H.264 (CPU)", "HEVC (NVIDIA)", "AV1 (NVIDIA)", "H.264 (AMD)"};
            counter("##grab_fps", mio::recordFps, 1, 1000000000, "%d FPS");
            counter("##grab_bitrate", mio::recordBitrate, 1, 1000000000, "%d Mbps");
            ui::combo("##grab_codec", mio::recordCodec, codecs, 5);
            slider("##grab_final", mio::recordEnd, 0.5f, 0.f, 1000000000.f, "Cortar %.1f s tras completar");
            static char filters[512] = "";
            static bool loaded = false;
            if (!loaded) {
                loaded = true;
                strcpy_s(filters, mio::recorderFilters().substr(0, sizeof(filters) - 1).c_str());
            }
            if (ui::input("##grab_filtros", filters, sizeof(filters), "Filtros de ffmpeg")) mio::setRecorderFilters(filters);
            counter("##grab_ancho", mio::recordWidth, 0, 1000000000, "Ancho: %d (0 = ventana)");
            counter("##grab_alto", mio::recordHeight, 0, 1000000000, "Alto: %d (0 = ventana)");
            if (ui::button("Abrir carpeta")) mio::openVideoFolder();
            const std::string state = mio::recorderStatus();
            if (!state.empty()) ui::text(state.c_str());
        }},
        {"Click Sounds", [] {
            counter("##clic_volumen", mio::clickVolume, 0, 1000000000, "Volumen %d%%");
            ui::checkbox("Sonido al soltar", &mio::clickReleases);
            if (ui::button("Abrir carpeta")) mio::openClickFolder();
            ui::sameLine();
            if (ui::button("Recargar")) mio::reloadClickSounds();
        }},
        {"Smart Startpos", [] {
            ui::checkbox("Modo de juego", &mio::smartMode);
            ui::checkbox("Velocidad", &mio::smartSpeed);
            ui::checkbox("Mini", &mio::smartMini);
            ui::checkbox("Dual", &mio::smartDual);
        }},
        {"Startpos Switcher", [] {
            choice("##teclas", mio::switcherKeys, "Q / E\0Flechas\0Z / X\0");
            ui::checkbox("Mostrar texto", &mio::switcherLabel);
            ui::checkbox("Flechas en pantalla", &mio::startButtons);
            ui::checkbox("Reiniciar la c\xC3\xA1mara", &mio::startResetCamera);
            slider("##sp_espera", mio::startDelay, 0.05f, 0.f, 1000000000.f, "Espera %.2f s");
            slider("##sp_escala", mio::startLabelScale, 0.05f, 0.1f, 1000000000.f, "Texto %.2fx");
            slider("##sp_opacidad", mio::startLabelAlpha, 0.05f, 0.f, 1.f, "Opacidad %.2f");
            slider("##sp_apagado", mio::startLabelFade, 0.05f, 0.f, 1.f, "En reposo %.2f");
            ui::color("Color del texto", mio::startLabelColor);
        }},
    };

    void settingsButton(const char* name) {
        for (const Panel& panel : panels) {
            if (std::strcmp(panel.name, name) != 0) continue;
            ui::sameLine();
            if (ui::arrow("ajustes")) ui::openPopup("opciones");
            if (ui::beginPopup("opciones")) {
                panel.draw();
                ui::endPopup();
            }
            return;
        }
    }

    void option(const Option& item) {
        ui::pushId(item.name);
        std::atomic<bool>* active = flag(item.name);
        const bool native = mio::isGameOption(item.name);
        bool value = active ? active->load() : native ? mio::gameOption(item.name) : item.checked;
        if (ui::checkbox(label(item.name).c_str(), &value, item.cheat ? ui::pack(gold) : 0) &&
            !((active || native) && mio::bindClick("opcion:" + std::string(item.name)))) {
            mio::log("casilla %s: %s", item.name, value ? "marcada" : "desmarcada");
            if (active) *active = value;
            else if (native) mio::setGameOption(item.name, value);
        }
        tooltip(item.name, active != nullptr || native);
        if (item.settings) settingsButton(item.name);
        ui::popId();
    }

    void field(const char* english, bool checked = false) {
        ui::pushId(english);
        ui::button(tr(english), 118.f * scale, true);
        pending();
        ui::sameLine();
        check("##activo", checked);
        ui::popId();
    }

    void combo(const char* id, const char* preview) {
        ui::pushId(id);
        ui::button(tr(preview), -1.f, true);
        pending();
        ui::popId();
    }

    void variables() {
        if (begin("Variables", {10.f, 640.f}, {192.f, 172.f})) {
            static const char* groups[] = {"Creador", "Nivel", "Jugador"};
            static const char* items[3][5] = {
                {"ID de objeto"},
                {"Saltos", "% normal", "% práctica", "ID de canción"},
                {"Posición X", "Posición Y"},
            };
            static const int counts[] = {1, 4, 2};
            static int group = 0;
            static int item = 0;
            static char value[32] = "";
            static mio::Result result{true, ""};

            ui::nextWidth(-1.f);
            if (ui::combo("##grupo", group, groups, 3)) {
                item = 0;
                value[0] = '\0';
                result = {true, ""};
            }
            ui::nextWidth(-1.f);
            if (ui::combo("##variable", item, items[group], counts[group])) {
                value[0] = '\0';
                result = {true, ""};
            }
            ui::nextWidth(-1.f);
            ui::input("##valor", value, sizeof(value), nullptr, true);
            float half = (ui::available() - ui::spacing()) * 0.5f;
            if (button("Get", half)) result = mio::readVariable(group, item, value, sizeof(value));
            ui::sameLine();
            if (button("Set", half)) result = mio::writeVariable(group, item, value);
            if (result.message[0]) {
                ui::textDisabled(result.message);
            }
        }
        ui::end();
    }

    void replay() {
        if (begin("Replay Engine", {854.f, 10.f}, {256.f, 420.f})) mio::macroPanel(scale);
        ui::end();
    }

    std::string bindName(const std::string& id) {
        if (id == "menu") return "Abrir men\u00fa";
        if (id == "paso") return "Avanzar un paso";
        if (id.rfind("opcion:", 0) == 0) return tr(id.c_str() + 7);
        if (id.rfind("macro:", 0) == 0) return std::string("Macro: ") + mio::macroActionName(std::atoi(id.c_str() + 6));
        if (id.rfind("accion:", 0) == 0) return tr(id.c_str() + 7);
        return id;
    }

    void runShortcut(const std::string& name);

    int heldJumps[2] = {0, 0};

    bool jumpShortcut(const std::string& name) {
        const bool second = name == "P2 Jump";
        if (!second && name != "P1 Jump") return false;
        const int key = mio::findKey("accion:" + name).key;
        if (heldJumps[second]) return true;
        mio::pressJump(true, !second);
        if (key && (GetAsyncKeyState(key) & 0x8000)) heldJumps[second] = key;
        else mio::pressJump(false, !second);
        return true;
    }

    void releaseJumps(int key) {
        for (int index = 0; index < 2; ++index)
            if (heldJumps[index] == key) {
                heldJumps[index] = 0;
                mio::pressJump(false, index == 0);
            }
    }

    void runBind(const std::string& id) {
        if (id.rfind("accion:", 0) == 0) {
            if (!jumpShortcut(id.substr(7))) runShortcut(id.substr(7));
            return;
        }
        if (id.rfind("macro:", 0) == 0) {
            mio::macroAction(std::atoi(id.c_str() + 6));
            return;
        }
        if (id.rfind("opcion:", 0) != 0) return;
        const char* name = id.c_str() + 7;
        std::atomic<bool>* active = flag(name);
        const bool native = mio::isGameOption(name);
        if (!active && !native) return;
        const bool value = active ? !active->load() : !mio::gameOption(name);
        mio::log("tecla %s: %s", name, value ? "marcada" : "desmarcada");
        if (active) *active = value;
        else mio::setGameOption(name, value);
    }

    void keybinds() {
        if (begin("Keybinds", {854.f, 440.f}, {256.f, 300.f})) {
            bool mode = mio::keyMode;
            if (ui::checkbox(label("Keybinds Mode").c_str(), &mode)) {
                mio::keyMode = mode;
                mio::cancelKey();
            }
            bool inside = mio::keysInLevel;
            if (ui::checkbox("Solo dentro del nivel", &inside)) {
                mio::keysInLevel = inside;
                mio::saveKeys();
            }
            if (!mio::askedKey().empty()) {
                const std::string asking = bindName(mio::askedKey());
                ui::text(("Presiona una tecla para: " + asking).c_str());
                ui::textDisabled("Esc cancela, Supr quita");
            } else if (mio::keyMode) {
                ui::textDisabled("Haz clic en una opci\u00f3n");
            }
            ui::separator();
            const std::vector<mio::KeyBind> binds = mio::keyBinds();
            for (const mio::KeyBind& bind : binds) {
                const std::string text = bindName(bind.id) + ": " + mio::keyText(bind.key, bind.mods) + "###tecla " + bind.id;
                if (ui::button(text.c_str(), -1.f)) mio::askKey(bind.id);
            }
        }
        ui::end();
    }

    void labels() {
        if (begin("Labels", {640.f, 432.f}, {208.f, 260.f})) mio::labelsPanel(scale);
        ui::end();
    }

    void toggle(const char* name, std::atomic<bool>& value, const char* shown) {
        bool checked = value;
        if (ui::checkbox(shown, &checked) && !mio::bindClick("opcion:" + std::string(name))) {
            value = checked;
            mio::log("casilla %s: %s", name, checked ? "marcada" : "desmarcada");
        }
        tooltip(name, true);
    }

    bool valueRow(const char* name, std::atomic<bool>& active, float& value, float step, float low, float high,
                  const char* format) {
        ui::pushId(name);
        ui::nextWidth(118.f * scale);
        const bool changed = ui::drag("##valor", value, step, low, high, format);
        ui::sameLine();
        toggle(name, active, "##activo");
        ui::popId();
        return changed;
    }

    void framerate() {
        if (begin("Framerate", {1116.f, 10.f}, {200.f, 376.f})) {
            constexpr float huge = 1000000000.f;
            valueRow("FPS Bypass", mio::fpsBypass, mio::fpsValue, 1.f, 1.f, huge, "%.2f FPS");
            if (valueRow("TPS Bypass", mio::tpsBypass, mio::tpsValue, 1.f, 1.f, huge, "%.2f TPS") && mio::syncTps)
                mio::lockValue = mio::tpsValue;
            ui::nextWidth(-1.f);
            if (ui::drag("##delta", mio::lockValue, 1.f, 1.f, huge, "LockDT: %.2f FPS") && mio::syncTps)
                mio::tpsValue = mio::lockValue;
            toggle("Lock Delta Enabled", mio::lockDelta, label("Lock Delta Enabled").c_str());
            ui::separator();
            valueRow("Speedhack", mio::speedhack, mio::speedValue, 0.01f, 0.0001f, huge, "Velocidad: %.4fx");
            valueRow("Pitch Shift", mio::pitchShift, mio::pitchValue, 0.1f, -12.f, 12.f, "Tono: %.1f ST");
            valueRow("Speedhack Audio", mio::audioSpeed, mio::audioValue, 0.01f, 0.0001f, huge, "Audio: %.4fx");
            toggle("Sync With Speedhack", mio::audioSync, label("Sync With Speedhack").c_str());
            ui::separator();
            toggle("Vertical Sync", mio::verticalSync, label("Vertical Sync").c_str());
            toggle("Real Time (Lock Delta)", mio::realTime, label("Real Time (Lock Delta)").c_str());
            const bool synced = mio::syncTps;
            toggle("Sync TPS with Lock DT", mio::syncTps, label("Sync TPS with Lock DT").c_str());
            if (mio::syncTps && !synced) mio::tpsValue = mio::lockValue;
        }
        ui::end();
    }

    bool themeOpen = false;

    void runShortcut(const std::string& name) {
        behind = open;
        mio::cancelKey();
        if (!jumpShortcut(name)) mio::shortcut(name);
        std::string level;
        if (mio::uncompleteAsked(level) || !mio::shortcutMessage().empty()) open = true;
    }

    void shortcutButton(const char* name, float width = -1.f) {
        static std::string armed;
        static ULONGLONG when = 0;
        const bool twice = std::strcmp(name, "Crash Game") == 0 || std::strcmp(name, "Restart Game") == 0;
        const bool waiting = twice && armed == name && GetTickCount64() - when < 3000;
        const std::string shown = waiting ? std::string("Presiona otra vez###") + name : label(name);
        if (ui::button(shown.c_str(), width) && !mio::bindClick("accion:" + std::string(name))) {
            if (twice && !waiting) {
                armed = name;
                when = GetTickCount64();
            } else {
                armed.clear();
                runShortcut(name);
            }
        }
        tooltip(name, true);
    }

    void jukebox() {
        void* level = mio::openLevel();
        const std::string key = mio::songKey(level);
        if (key.empty()) {
            jukeboxOpen = false;
            return;
        }
        const ui::Vec size{360.f * scale, 320.f * scale};
        if (ui::window("canciones", "Mis canciones", {(ui::screen().x - size.x) * 0.5f, (ui::screen().y - size.y) * 0.5f}, size)) {
            const std::string active = mio::songActive(key);
            bool original = active.empty();
            if (ui::checkbox("Canci\u00f3n original##jukebox", &original)) mio::songSelect(key, "");
            ui::separator();
            const std::vector<std::string> list = mio::songList(key);
            for (size_t index = 0; index < list.size(); ++index) {
                const std::string& path = list[index];
                const size_t slash = path.find_last_of("\\/");
                std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
                name = name.substr(0, name.find_last_of('.'));
                ui::pushId(std::to_string(index).c_str());
                bool chosen = path == active;
                if (ui::checkbox((name + "##cancion").c_str(), &chosen)) mio::songSelect(key, path);
                if (ui::button("Quitar", 0.f, true)) mio::songRemove(key, path);
                ui::popId();
            }
            if (list.empty()) ui::textDisabled("Sin canciones agregadas");
            ui::separator();
            if (ui::button("Agregar canci\u00f3n", -1.f)) mio::changeSong(level);
            ui::textDisabled("Vuelve a entrar para aplicar el cambio");
            if (ui::button("Cambiar icono##jukebox", -1.f) && mio::changeIcon()) ui::forgetPicture();
            if (ui::button("Cerrar##jukebox", -1.f)) jukeboxOpen = false;
        }
        ui::end();
    }

    void drawSongIcon() {
        const float r = iconRadius;
        const ui::Vec at = iconPlace;
        ui::Canvas& list = ui::foreground();
        float aspect = 1.f;
        const unsigned picture = ui::loadPicture(L"Mio\\icono_canciones.png", aspect);
        const float wide = aspect < 1.f ? r * aspect : r;
        const float tall = aspect > 1.f ? r / aspect : r;
        if (picture) list.picture({at.x - wide, at.y - tall}, {at.x + wide, at.y + tall}, picture);
        else list.circleFilled(at, r * 0.8f, ui::rgba(105, 215, 60, 255));
    }

    void shortcuts() {
        if (begin("Shortcuts", {1322.f, 10.f}, {174.f, 362.f})) {
            for (const char* name : {"Options", "Graphics Settings", "Quests Page", "Open Mobile UI", "Reset Level",
                                     "Practice Mode", "Place Checkpoint", "Remove Checkpoint", "Level Password",
                                     "Recount Secret Coins", "P1 Jump", "P2 Jump", "Inject DLL",
                                     "Change Song", "Restore Song",
                                     "Reset Volume", "Uncomplete Level"})
                shortcutButton(name);
            float half = (ui::available() - ui::spacing()) * 0.5f;
            shortcutButton("Resources", half);
            ui::sameLine();
            shortcutButton("AppData", half);
            for (const char* name : {"Mio AppData", "Crash Game", "Restart Game"}) shortcutButton(name);
            if (!mio::shortcutMessage().empty()) ui::textDisabled(mio::shortcutMessage().c_str());
        }
        ui::end();
    }

    struct Cheat {
        const char* name;
        std::atomic<bool>* value;
    };

    std::vector<Cheat> activeCheats() {
        const Cheat all[] = {
            {"Noclip", &mio::noclip},
            {"Salto infinito", &mio::jumpHack},
            {"Completar al instante", &mio::instantComplete},
            {"Autoclic", &mio::autoClicker},
            {"Clics dobles", &mio::dualClicks},
            {"Paso a paso", &mio::frameStepper},
            {"Shipcopter", &mio::shipcopter},
            {"Monedas autom\u00e1ticas", &mio::autoPickupCoins},
            {"Forzar plataforma", &mio::forcePlatformer},
            {"Ver cajas", &mio::showHitboxes},
            {"Multiplicar cajas", &mio::hitboxMultiplier},
            {"Cambiar startpos", &mio::startPosSwitcher},
            {"Modos en plataforma", &mio::allModesPlatformer},
            {"Modo estructura", &mio::layoutMode},
            {"Ver trayectoria", &mio::showTrajectory},
            {"Fijar delta", &mio::lockDelta},
            {"Todo atravesable", &mio::allPassable},
            {"Parar al morir", &mio::stopOnDeath},
            {"Pr\u00e1ctica desde 0%", &mio::zeroPractice},
        };
        std::vector<Cheat> found;
        for (const Cheat& cheat : all)
            if (*cheat.value) found.push_back(cheat);
        if (mio::speedhack && mio::speedValue != 1.f) found.push_back({"Velocidad del juego", &mio::speedhack});
        if (mio::tpsBypass && mio::tpsValue != 240.f) found.push_back({"Cambiar TPS", &mio::tpsBypass});
        return found;
    }

    void disableCheats() {
        for (const Cheat& cheat : activeCheats()) *cheat.value = false;
        if (mio::macroRunning) mio::macroAction(0);
        mio::log("trampas desactivadas desde Ajustes");
    }

    void settings() {
        if (begin("Mio Settings", {1502.f, 10.f}, {194.f, 240.f})) {
            ui::nextWidth(-1.f);
            ui::input("##buscar", search, sizeof(search), tr("Search:"));
            bool centered = mio::centerMenu;
            if (ui::checkbox(label("Horizontal Center").c_str(), &centered)) {
                mio::centerMenu = centered;
                if (centered) ui::centerWindows();
                else ui::resetWindows();
            }
            tooltip("Horizontal Center", true);
            if (button("Show Cheat Hack List")) ui::openPopup("trampas");
            tooltip("Show Cheat Hack List", true);
            if (ui::beginPopup("trampas")) {
                const std::vector<Cheat> found = activeCheats();
                if (found.empty() && !mio::macroRunning) ui::text("No hay trampas activas");
                for (const Cheat& cheat : found) ui::text(cheat.name);
                if (mio::macroRunning) ui::text("Macro reproduciendo");
                ui::endPopup();
            }
            if (button("Disable cheating hacks")) disableCheats();
            tooltip("Disable cheating hacks", true);
            ui::separator();
            if (button("Refresh Layout")) {
                ui::resetWindows();
                if (mio::centerMenu) ui::centerWindows();
            }
            tooltip("Refresh Layout", true);
            if (button("Theme Editor")) themeOpen = !themeOpen;
            tooltip("Theme Editor", true);
            ui::separator();
            static const char* const layouts[] = {"Ventanas", "Barra lateral", "Pesta\u00f1as"};
            ui::nextWidth(-1.f);
            ui::combo("##diseno", mio::menuLayout, layouts, 3);
            ui::checkbox("Desenfocar el fondo", &mio::menuBlur);
            if (mio::menuBlur) {
                ui::nextWidth(-1.f);
                ui::drag("##desenfoque", mio::blurRadius, 0.05f, 0.f, 1000000000.f, "Desenfoque %.2f");
            }
            static const char* const faces[] = {"Rubik", "Segoe UI", "Arial", "Verdana", "Tahoma", "Consolas", "Comic Sans MS"};
            static int wanted = 0;
            if (!wanted) wanted = mio::menuScale;
            ui::nextWidth(-1.f);
            ui::drag("##escala", wanted, 1, 50, 1000000000, "Escala %d%%");
            if (wanted != mio::menuScale && !(GetAsyncKeyState(VK_LBUTTON) & 0x8000)) mio::menuScale = wanted;
            ui::nextWidth(-1.f);
            ui::combo("##fuente", mio::menuFont, faces, 7);
        }
        ui::end();
    }

    void themeEditor() {
        if (!themeOpen) return;
        if (begin("Theme Editor", {1300.f, 380.f}, {230.f, 220.f})) {
            ui::color("Color principal", mio::themeAccent);
            ui::color("Fondo", mio::themeBackground);
            ui::color("Texto", mio::themeText);
            ui::color("Casillas", mio::themeFrame);
            ui::separator();
            static const char* const names[] = {"Catppuccin", "Gruvbox", "MegaHack", "MegaOverlay", "OpenHack"};
            static const unsigned presets[5][4] = {{0x8AADF4, 0x24273A, 0xCAD3F5, 0x363A4F},
                                                   {0xD79921, 0x282828, 0xEBDBB2, 0x3C3836},
                                                   {0x4CC299, 0x292929, 0xFFFFFF, 0x3A3A3A},
                                                   {0xAB2CB7, 0x111111, 0xBBBBBB, 0x2B2B2B},
                                                   {0xBA87FC, 0x111111, 0xFFFFFF, 0x2F2F2F}};
            for (int preset = 0; preset < 5; ++preset) {
                if (!ui::button(names[preset], -1.f)) continue;
                float* targets[4] = {mio::themeAccent, mio::themeBackground, mio::themeText, mio::themeFrame};
                for (int color = 0; color < 4; ++color)
                    for (int part = 0; part < 3; ++part)
                        targets[color][part] = ((presets[preset][color] >> (16 - 8 * part)) & 0xFF) / 255.f;
            }
            ui::separator();
            if (ui::button("Restaurar colores", -1.f)) {
                const float defaults[4][3] = {{0.561f, 0.659f, 0.749f}, {0.067f, 0.086f, 0.106f},
                                              {0.788f, 0.839f, 0.871f}, {0.153f, 0.196f, 0.235f}};
                float* targets[4] = {mio::themeAccent, mio::themeBackground, mio::themeText, mio::themeFrame};
                for (int color = 0; color < 4; ++color)
                    for (int part = 0; part < 3; ++part) targets[color][part] = defaults[color][part];
            }
            if (ui::button("Cerrar", -1.f)) themeOpen = false;
        }
        ui::end();
    }

    void drawConfirm(const std::string& question) {
        ui::dialog("Confirmar");
        ui::text(question.c_str());
        if (ui::button("S\u00ed", 110.f * scale)) mio::answerConfirm(true);
        ui::sameLine();
        if (ui::button("No", 110.f * scale)) mio::answerConfirm(false);
        ui::end();
    }

    void drawUncomplete(const std::string& level) {
        ui::dialog("Quitar completado");
        ui::text(("\u00bfBorrar el progreso, las estrellas y las monedas de " + level + "?").c_str());
        if (ui::button("Borrar", 110.f * scale)) mio::answerUncomplete(true);
        ui::sameLine();
        if (ui::button("Cancelar##completado", 110.f * scale)) mio::answerUncomplete(false);
        ui::end();
    }

    void drawExit() {
        ui::dialog("Salir del nivel");
        ui::text("\u00bfSeguro que quieres salir?");
        if (ui::button("Salir", 110.f * scale)) mio::confirmExit(true);
        ui::sameLine();
        if (ui::button("Cancelar", 110.f * scale)) mio::confirmExit(false);
        ui::end();
    }

    void drawIndicator() {
        const bool cheated = mio::attemptCheated || mio::cheating();
        const ui::Vec screen = ui::screen();
        const float radius = mio::indicatorSize * scale;
        const float margin = radius + 8.f * scale;
        const ui::Vec place{(mio::indicatorCorner & 1) ? screen.x - margin : margin,
                            (mio::indicatorCorner & 2) ? screen.y - margin : margin};
        const int alpha = static_cast<int>(mio::indicatorOpacity * 2.55f);
        ui::foreground().circleFilled(place, radius, cheated ? ui::rgba(235, 60, 60, alpha) : ui::rgba(70, 215, 100, alpha));
    }

    void drawShapes() {
        const ui::Vec screen = ui::screen();
        ui::Canvas& list = ui::background();
        uint32_t colors[] = {ui::rgba(60, 130, 255, 255), ui::rgba(255, 60, 60, 255), ui::rgba(70, 230, 120, 255),
                             ui::rgba(255, 240, 80, 255), ui::rgba(0, 255, 255, 255), ui::rgba(255, 0, 230, 255),
                             ui::rgba(0, 255, 50, 255), ui::rgba(255, 150, 0, 255)};
        if (mio::boxCustom)
            for (int kind = 0; kind < 8; ++kind)
                colors[kind] = ui::pack({mio::boxColors[kind][0], mio::boxColors[kind][1], mio::boxColors[kind][2], 1.f});
        const uint32_t alpha = static_cast<uint32_t>(mio::boxFill * 2.55f) << 24;
        const float thickness = mio::boxThickness;
        for (const mio::Shape& shape : mio::hitboxShapes()) {
            if ((shape.kind == 3 || shape.kind >= 6) && !mio::boxPlayer) continue;
            if (shape.corners) {
                ui::Vec points[4];
                for (int index = 0; index < shape.corners; ++index)
                    points[index] = {shape.points[index * 2] * screen.x, shape.points[index * 2 + 1] * screen.y};
                const uint32_t inside = (colors[shape.kind] & 0x00FFFFFFu) | alpha;
                if (alpha && shape.corners == 3) list.triangle(points[0], points[1], points[2], inside);
                if (alpha && shape.corners == 4) list.quad(points[0], points[1], points[2], points[3], inside);
                for (int index = 0; index < shape.corners; ++index)
                    list.line(points[index], points[(index + 1) % shape.corners], colors[shape.kind], thickness);
                continue;
            }
            const ui::Vec low{shape.left * screen.x, shape.top * screen.y};
            const ui::Vec high{shape.right * screen.x, shape.bottom * screen.y};
            const uint32_t fill = (colors[shape.kind] & 0x00FFFFFFu) | alpha;
            if (shape.radius > 0.f) {
                const ui::Vec center{(low.x + high.x) * 0.5f, (low.y + high.y) * 0.5f};
                if (alpha) list.circleFilled(center, shape.radius * screen.x, fill);
                list.circle(center, shape.radius * screen.x, colors[shape.kind], thickness);
            } else {
                if (alpha) list.rectFilled(low, high, fill);
                list.rect(low, high, colors[shape.kind], thickness);
            }
        }
    }

    void drawTrajectory() {
        const ui::Vec screen = ui::screen();
        const float thickness = std::fmax(1.f, 1.6f * scale);
        for (const mio::Segment& part : mio::trajectory())
            ui::background().line({part.fromX * screen.x, part.fromY * screen.y}, {part.toX * screen.x, part.toY * screen.y},
                                  part.holding ? ui::rgba(40, 255, 90, 255) : ui::rgba(255, 50, 50, 255), thickness);
    }

    void navigation() {
        std::vector<const char*> names;
        for (const Window& window : windows) names.push_back(window.name);
        for (const char* name : {"Variables", "Replay Engine", "Keybinds", "Labels", "Framerate", "Shortcuts", "Mio Settings",
                                 "Theme Editor"})
            names.push_back(name);
        const bool side = mio::menuLayout == 1;
        if (ui::window(side ? "nav#lateral" : "nav#pestanas", "Mio", {10.f * scale, 10.f * scale},
                       side ? ui::Vec{180.f * scale, 640.f * scale} : ui::Vec{900.f * scale, 190.f * scale})) {
            int column = 0;
            for (const char* name : names) {
                if (!side && column++ % 6) ui::sameLine();
                const std::string text = (section == name ? "> " : "") + std::string(tr(name)) + "###nav" + name;
                if (!ui::button(text.c_str(), side ? -1.f : 140.f * scale)) continue;
                section = name;
                if (section == "Theme Editor") themeOpen = true;
            }
        }
        ui::end();
    }

    void draw() {
        if (mio::menuLayout) navigation();
        ui::background().rectFilled({0.f, 0.f}, ui::screen(), ui::rgba(5, 10, 16, 110));
        for (const Window& window : windows) {
            if (begin(window.name, window.position, window.size))
                for (const Option& item : window.options)
                    if (matches(item.name)) option(item);
                if (std::strcmp(window.name, "Level") == 0) ui::checkbox("Icono de Mis canciones", &mio::jukeboxIcon);
            ui::end();
        }
        variables();
        mio::labelsEditor(scale);
        replay();
        keybinds();
        labels();
        framerate();
        shortcuts();
        settings();
        themeEditor();
    }

    bool iconClick(HWND window, LPARAM lparam) {
        if (!iconShown) return false;
        RECT area{};
        GetClientRect(window, &area);
        if (area.right <= 0 || area.bottom <= 0) return false;
        const float x = static_cast<short>(LOWORD(lparam)) * ui::screen().x / area.right - iconPlace.x;
        const float y = static_cast<short>(HIWORD(lparam)) * ui::screen().y / area.bottom - iconPlace.y;
        if (x * x + y * y > iconRadius * iconRadius) return false;
        jukeboxOpen = !jukeboxOpen;
        return true;
    }

    bool arrowClick(HWND window, LPARAM lparam) {
        if (!arrowsShown || !mio::inLevel) return false;
        RECT area{};
        GetClientRect(window, &area);
        if (area.right <= 0 || area.bottom <= 0) return false;
        const float x = static_cast<short>(LOWORD(lparam)) * ui::screen().x / area.right;
        const float y = static_cast<short>(HIWORD(lparam)) * ui::screen().y / area.bottom;
        for (int side = 0; side < 2; ++side) {
            if (x < arrowArea[side].x || x > arrowArea[side].x + arrowSize || y < arrowArea[side].y ||
                y > arrowArea[side].y + arrowSize)
                continue;
            mio::startPosMove(side ? 1 : -1);
            return true;
        }
        return false;
    }

    bool isInput(UINT message) {
        return (message >= WM_MOUSEFIRST && message <= WM_MOUSELAST) || (message >= WM_KEYFIRST && message <= WM_KEYLAST) ||
               message == WM_INPUT;
    }

    LRESULT CALLBACK proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
        if (message == WM_CLOSE) mio::recorderShutdown();
        if (message == WM_RBUTTONDOWN && !open && mio::clickTeleport) {
            RECT area{};
            GetClientRect(window, &area);
            if (area.right > 0 && area.bottom > 0)
                mio::teleport(static_cast<short>(LOWORD(lparam)) / static_cast<float>(area.right),
                              static_cast<short>(HIWORD(lparam)) / static_cast<float>(area.bottom));
        }
        if (message == WM_LBUTTONDOWN && !open && iconClick(window, lparam)) return 0;
        if (message == WM_LBUTTONDOWN && !open && jukeboxOpen &&
            !ui::covers("canciones", {static_cast<float>(static_cast<short>(LOWORD(lparam))),
                                      static_cast<float>(static_cast<short>(HIWORD(lparam)))})) {
            jukeboxOpen = false;
            return 0;
        }
        if (message == WM_LBUTTONDOWN && !open && arrowClick(window, lparam)) return 0;
        if (message == WM_KEYDOWN && wparam == VK_ESCAPE && jukeboxOpen && !open) {
            jukeboxOpen = false;
            return 0;
        }
        std::vector<std::string> fired;
        if (message == WM_KEYUP || message == WM_SYSKEYUP) releaseJumps(static_cast<int>(wparam));
        const mio::KeyResult result = mio::keyMessage(message, wparam, lparam, open && ui::typing(), fired);
        if (result == mio::KeyResult::menu) {
            open = !open;
            behind = false;
            if (!open) mio::cancelKey();
            return 0;
        }
        if (result == mio::KeyResult::used) return 0;
        for (const std::string& id : fired) runBind(id);
        if (mio::steerPlatformer(message, wparam, open || jukeboxOpen || mio::exitAsked)) return 0;
        if (open || jukeboxOpen || mio::exitAsked) {
            ui::message(window, message, wparam, lparam);
            if (!open) behind = false;
            const bool mouse = message >= WM_MOUSEFIRST && message <= WM_MOUSELAST;
            const bool escape = (message == WM_KEYDOWN || message == WM_KEYUP) && wparam == VK_ESCAPE;
            const bool outside = mouse && (message == WM_LBUTTONUP ||
                                           !ui::overWindow({static_cast<float>(static_cast<short>(LOWORD(lparam))),
                                                            static_cast<float>(static_cast<short>(HIWORD(lparam)))}));
            if (behind && (outside || escape)) return CallWindowProcW(originalProc, window, message, wparam, lparam);
            if (message == WM_SETCURSOR && LOWORD(lparam) == HTCLIENT) {
                SetCursor(nullptr);
                return TRUE;
            }
            if (isInput(message) && message != WM_KEYUP && message != WM_LBUTTONUP) return 0;
        }
        return CallWindowProcW(originalProc, window, message, wparam, lparam);
    }

    void applyResize(HWND window) {
        static HWND previousWindow = nullptr;
        static LONG_PTR added = 0;
        if (window != previousWindow) {
            previousWindow = window;
            added = 0;
        }
        LONG_PTR current = GetWindowLongPtrW(window, GWL_STYLE);
        static WINDOWPLACEMENT placement{sizeof(WINDOWPLACEMENT)};
        static bool placed = false;
        if (mio::freeResize && !placed) placed = GetWindowPlacement(window, &placement) != 0;
        if (!mio::freeResize && placed) {
            placed = false;
            if (added) SetWindowPlacement(window, &placement);
        }
        if (mio::freeResize) {
            if (!(current & WS_CAPTION)) return;
            const LONG_PTR missing = (WS_THICKFRAME | WS_MAXIMIZEBOX) & ~current;
            if (!missing) return;
            added |= missing;
            current |= missing;
        } else {
            if (!added) return;
            current &= ~added;
            added = 0;
        }
        SetWindowLongPtrW(window, GWL_STYLE, current);
        SetWindowPos(window, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }

    void drawTint() {
        const ui::Rgba color{mio::tintColor[0], mio::tintColor[1], mio::tintColor[2], mio::tintAlpha};
        ui::background().rectFilled({0.f, 0.f}, ui::screen(), ui::pack(color));
    }

    HGLRC menuContext = nullptr;
    GLuint marker = 0;

    bool lost(HWND window) {
        return wglGetCurrentContext() != menuContext || !glIsTexture(marker) ||
               GetWindowLongPtrW(window, GWLP_WNDPROC) != reinterpret_cast<LONG_PTR>(&proc);
    }

    BOOL WINAPI swap(HDC device) {
        HWND window = WindowFromDC(device);
        if (ready && window && lost(window)) {
            ready = false;
            open = false;
            mio::log("el juego recreo la ventana: menu reconectado");
        }
        if (!ready && window && wglGetCurrentContext()) {
            menuContext = wglGetCurrentContext();
            GLint previousTexture = 0;
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);
            glGenTextures(1, &marker);
            glBindTexture(GL_TEXTURE_2D, marker);
            glBindTexture(GL_TEXTURE_2D, previousTexture);
            RECT area{};
            GetClientRect(window, &area);
            float sx = (area.right - area.left) / 1700.f;
            float sy = (area.bottom - area.top) / 1047.f;
            scale = sx < sy ? sx : sy;
            if (scale < 0.6f) scale = 0.6f;
            baseScale = scale;
            ui::init(window, scale, theme());
            mio::watchCrashes();
            mio::log("menu listo: ventana %ldx%ld, escala %.2f, OpenGL %s", area.right - area.left, area.bottom - area.top,
                     scale, reinterpret_cast<const char*>(glGetString(GL_VERSION)));
            if (GetWindowLongPtrW(window, GWLP_WNDPROC) != reinterpret_cast<LONG_PTR>(&proc))
                originalProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&proc)));
            if (mio::freeResize && mio::maximizeOnStart) ShowWindow(window, SW_MAXIMIZE);
            ready = true;
        }
        if (ready) {
            mio::gameFrame();
            applyResize(window);
            static int appliedScale = 100;
            static int appliedFont = 0;
            static HGLRC appliedContext = nullptr;
            if (appliedContext != menuContext) {
                appliedContext = menuContext;
                appliedScale = 100;
                appliedFont = 0;
            }
            if (appliedScale != mio::menuScale || appliedFont != mio::menuFont) {
                static const char* const faces[] = {"", "Segoe UI", "Arial", "Verdana", "Tahoma", "Consolas", "Comic Sans MS"};
                appliedScale = mio::menuScale;
                appliedFont = mio::menuFont;
                scale = baseScale * std::max(1, appliedScale) / 100.f;
                ui::setFace(faces[std::clamp(appliedFont, 0, 6)]);
                ui::rebuild(window, scale, theme());
                ui::resetWindows();
                if (mio::centerMenu) ui::centerWindows();
            }
        }
        static bool wasOpen = false;
        if (open != wasOpen) {
            wasOpen = open;
            mio::log(open ? "menu abierto" : "menu cerrado");
            if (!open) mio::reportChanges();
        }
        std::string uncompleting;
        const bool asking = mio::uncompleteAsked(uncompleting);
        const float shown = ready && open ? 1.f : 0.f;
        std::string question;
        const bool confirming = mio::confirmAsked(question);
        float cornerX = 0.f, cornerY = 0.f;
        const bool page = ready && (mio::jukeboxIcon || jukeboxOpen) && !mio::inLevel && mio::songCorner(cornerX, cornerY);
        if (!page) jukeboxOpen = false;
        iconShown = page && mio::jukeboxIcon && !open;
        const bool modal = open || jukeboxOpen || mio::exitAsked || asking || confirming;
        static bool centered = false;
        if (ready && !centered && mio::centerMenu) ui::centerWindows();
        centered = centered || (ready && open);
        const bool indicator = mio::cheatIndicator && mio::inLevel &&
                               (!mio::onlyCheating || mio::attemptCheated || mio::cheating());
        static bool wasInLevel = false;
        static ULONGLONG noticeUntil = 0;
        if (mio::inLevel && !wasInLevel && mio::safeWarn && mio::safeActive()) noticeUntil = GetTickCount64() + 4000;
        wasInLevel = mio::inLevel;
        const bool notice = mio::inLevel && GetTickCount64() < noticeUntil;
        mio::menuOpen = modal;
        char startPos[64]{};
        const bool label = mio::startPosLabel(startPos, sizeof(startPos));
        if (!label) arrowsShown = false;
        const bool boxes = mio::showHitboxes && (!mio::boxOnlyDeath || mio::playerDead) && !mio::hitboxShapes().empty();
        const bool path = mio::showTrajectory && mio::inLevel && !mio::trajectory().empty();
        const bool tags = ready && mio::labelsVisible(open);
        if (ready) mio::recorderFrame(window);
        if (ready && (shown > 0.f || mio::countdownLeft() > 0.f || mio::showTaps || iconShown || mio::recorderActive() || notice || tags || modal || indicator || label || boxes || path || mio::tintAlpha > 0.f)) {
            ui::setTheme(theme());
            ui::newFrame(window, modal);
            if (mio::tintAlpha > 0.f) drawTint();
            ui::setBlur(mio::menuBlur ? mio::blurRadius * shown : 0.f);
            if (open || shown > 0.f) draw();
            if (iconShown) {
                iconRadius = ui::screen().y * 0.075f;
                iconPlace = {cornerX * ui::screen().x, cornerY * ui::screen().y};
                drawSongIcon();
            }
            if (jukeboxOpen) jukebox();
            if (asking) drawUncomplete(uncompleting);
            if (confirming) drawConfirm(question);
            if (mio::exitAsked) drawExit();
            if (indicator) drawIndicator();
            if (boxes) drawShapes();
            if (mio::showTaps && (GetAsyncKeyState(VK_LBUTTON) & 0x8000)) {
                POINT cursor{};
                RECT area{};
                if (GetForegroundWindow() == window && GetCursorPos(&cursor) && ScreenToClient(window, &cursor) &&
                    GetClientRect(window, &area) && area.right > 0 && area.bottom > 0) {
                    const ui::Vec at{cursor.x * ui::screen().x / area.right, cursor.y * ui::screen().y / area.bottom};
                    const float radius = 16.f * mio::tapScale * scale * 2.f;
                    const uint32_t tint = ui::pack({mio::tapColor[0], mio::tapColor[1], mio::tapColor[2], mio::tapOpacity / 100.f});
                    if (mio::tapFill) ui::foreground().circleFilled(at, radius, tint);
                    ui::foreground().circle(at, radius, tint, 1.f + mio::tapStroke * 0.5f);
                }
            }
            const float waiting = mio::countdownLeft();
            if (waiting > 0.f) {
                char number[16];
                std::snprintf(number, sizeof(number), "%d", static_cast<int>(std::ceil(waiting)));
                ui::foreground().text({ui::screen().x * 0.5f - 12.f * scale, ui::screen().y * 0.35f},
                                      ui::rgba(255, 215, 90, 255), number, nullptr, 4.f);
            }
            if (tags) mio::drawLabels(scale);
            if (notice)
                ui::foreground().text({ui::screen().x * 0.5f - 190.f * scale, 46.f * scale}, ui::rgba(255, 215, 90, 255),
                                      "Modo seguro activo: no se guarda el progreso");
            if (mio::recorderActive()) {
                ui::foreground().circleFilled({ui::screen().x - 70.f * scale, 22.f * scale}, 7.f * scale,
                                              ui::rgba(230, 40, 40, 255));
                ui::foreground().text({ui::screen().x - 56.f * scale, 13.f * scale}, ui::rgba(255, 255, 255, 230), "REC");
            }
            if (path) drawTrajectory();
            if (label)
                ui::foreground().text({ui::screen().x * 0.5f - 80.f * scale * mio::startLabelScale,
                                       ui::screen().y - 30.f * scale * mio::startLabelScale},
                                      ui::pack({mio::startLabelColor[0], mio::startLabelColor[1], mio::startLabelColor[2],
                                                mio::startLabelAlpha *
                                                    (mio::startPosChangedAgo() < 3.f ? 1.f : mio::startLabelFade)}),
                                      startPos, nullptr, mio::startLabelScale);
            arrowsShown = label && mio::startButtons;
            if (arrowsShown) {
                const float size = 14.f * scale * mio::startLabelScale;
                const float middle = ui::screen().y - 30.f * scale * mio::startLabelScale + size * 0.6f;
                const uint32_t tint = ui::pack({mio::startLabelColor[0], mio::startLabelColor[1], mio::startLabelColor[2],
                                                mio::startLabelAlpha});
                for (int side = 0; side < 2; ++side) {
                    const float way = side ? 1.f : -1.f;
                    const float centre = ui::screen().x * 0.5f + way * 130.f * scale * mio::startLabelScale;
                    arrowArea[side] = {centre - size * 1.5f, middle - size * 1.5f};
                    arrowSize = size * 3.f;
                    ui::foreground().triangle({centre + way * size, middle}, {centre - way * size, middle - size},
                                              {centre - way * size, middle + size}, tint);
                }
            }
            ui::render();
            if (open) mio::saveSettings();
        }
        return originalSwap(device);
    }

    DWORD WINAPI install(LPVOID) {
        HMODULE cocos = GetModuleHandleW(L"libcocos2d.dll");
        if (cocos)
            mio::replaceImport(cocos, "GDI32.dll", "SwapBuffers", reinterpret_cast<void*>(&swap), reinterpret_cast<void**>(&originalSwap));
        return 0;
    }

}

namespace mio {
    void startMenu() {
        loadKeys();
        if (const HANDLE thread = CreateThread(nullptr, 0, install, nullptr, 0, nullptr)) CloseHandle(thread);
    }
}
