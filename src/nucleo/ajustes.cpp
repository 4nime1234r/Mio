#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include "nucleo/estado.hpp"
#include "nucleo/registro.hpp"

namespace {

    struct Entry {
        const char* key;
        std::atomic<bool>* shared;
        bool* flag;
        int* number;
        float* decimal;
    };

    constexpr const char* path = "Mio\\opciones.txt";

    const Entry entries[] = {
        {"noclip", &mio::noclip},
        {"sin_efecto_muerte", &mio::noDeathEffect},
        {"sin_parpadeo", &mio::noRespawnBlink},
        {"sin_transicion", &mio::noTransition},
        {"iconos", &mio::unlockIcons},
        {"musica_practica", &mio::practiceMusic},
        {"modo_seguro", &mio::safeMode},
        {"ventana_libre", &mio::freeResize},
        {"volumen_bajo", &mio::lowVolume},
        {"filtro_letras", &mio::characterFilter},
        {"limite_puntos", &mio::checkpointLimit},
        {"niveles_principales", &mio::mainLevels},
        {"editor_musica", &mio::musicCustomizer},
        {"bufer_pausa", &mio::pauseBuffering},
        {"limite_barras", &mio::sliderLimit},
        {"texto_largo", &mio::textLength},
        {"sala_tesoro", &mio::treasureRoom},
        {"tiendas", &mio::unlockShops},
        {"bovedas", &mio::unlockVaults},
        {"ocultar_boton_pausa", &mio::hidePauseButton},
        {"ocultar_menu_pausa", &mio::hidePauseMenu},
        {"sin_circulos", &mio::noCircles},
        {"sin_circulos_efecto", &mio::noEffectCircles},
        {"sin_anillo", &mio::noOrbRing},
        {"sin_circulo_portal", &mio::noPortalCircle},
        {"sin_salida_dual", &mio::noExitDual},
        {"ocultar_logros", &mio::hideAchievements},
        {"sin_shaders", &mio::noShaders},
        {"sin_particulas", &mio::noParticles},
        {"cifras_completas", &mio::noShortNumbers},
        {"sin_particulas_clasico", &mio::noParticlesClassic},
        {"pulso_dsp", &mio::dspPulse},
        {"pulso_dsp_fuerza", nullptr, nullptr, nullptr, &mio::dspStrength},
        {"ocultar_jugador", &mio::hidePlayer},
        {"ocultar_final", &mio::hideComplete},
        {"sin_aviso_record", &mio::noNewBest},
        {"sin_fuego_dash", &mio::noDashFire},
        {"sin_fuego_robot", &mio::noRobotFire},
        {"sin_marcas_muerte", &mio::noDeathMarkers},
        {"sin_zoom", &mio::noCameraZoom},
        {"sin_mover_camara", &mio::noCameraMove},
        {"sin_espejo", &mio::noMirror},
        {"sin_rayos_portal", &mio::noPortalLighting},
        {"sin_destello_fondo", &mio::noBackgroundFlash},
        {"sin_brillo", &mio::noGlow},
        {"proteger_tower", &mio::towerGuard},
        {"final_rapido", &mio::fastComplete},
        {"cofres_rapidos", &mio::fastChest},
        {"anti_expulsion", &mio::antiKick},
        {"practica_auto", &mio::autoPractice},
        {"detalle_bajo_auto", &mio::autoLdm},
        {"sin_sacudidas_auto", &mio::autoDisableShake},
        {"ignorar_esc", &mio::ignoreEsc},
        {"forzar_plataforma", &mio::forcePlatformer},
        {"tiempo_reaparicion", &mio::respawnTime},
        {"reaparicion_segundos", nullptr, nullptr, nullptr, &mio::respawnSeconds},
        {"salto_infinito", &mio::jumpHack},
        {"completar_al_instante", &mio::instantComplete},
        {"seguro_auto", &mio::autoSafeMode},
        {"confirmar_salida", &mio::confirmExitEnabled},
        {"muerte_auto", &mio::autoKill},
        {"autoclic", &mio::autoClicker},
        {"clics_dobles", &mio::dualClicks},
        {"paso_a_paso", &mio::frameStepper},
        {"shipcopter", &mio::shipcopter},
        {"indicador_trampas", &mio::cheatIndicator},
        {"monedas_auto", &mio::autoPickupCoins},
        {"monedas_practica", &mio::coinsInPractice},
        {"menu_jugable", &mio::menuGameplay},
        {"pausa_al_completar", &mio::pauseDuringComplete},
        {"muerte_porcentaje", nullptr, nullptr, nullptr, &mio::autoKillPercent},
        {"autoclic_pulsado", nullptr, nullptr, &mio::clickHoldSteps},
        {"autoclic_suelto", nullptr, nullptr, &mio::clickReleaseSteps},
        {"autoclic_p1", nullptr, &mio::clickPlayer1},
        {"autoclic_p2", nullptr, &mio::clickPlayer2},
        {"cambiar_startpos", &mio::startPosSwitcher},
        {"ver_cajas", &mio::showHitboxes},
        {"multiplicar_cajas", &mio::hitboxMultiplier},
        {"ensordecer_auto", &mio::autoDeafen},
        {"caja_solidos", nullptr, nullptr, nullptr, &mio::hitboxSolid},
        {"caja_peligros", nullptr, nullptr, nullptr, &mio::hitboxHazard},
        {"ensordecer_porcentaje", nullptr, nullptr, nullptr, &mio::deafenPercent},
        {"startpos_inteligente", &mio::smartStartPos},
        {"arreglo_practica", &mio::practiceFix},
        {"reverberacion", &mio::reverbEffect},
        {"descargar_cancion_auto", &mio::autoSongDownload},
        {"modos_en_plataforma", &mio::allModesPlatformer},
        {"copiar_sin_clave", &mio::copyHack},
        {"objetos_propios_sin_limite", &mio::customObjectBypass},
        {"desplazamiento_libre", &mio::freeScroll},
        {"ocultar_editor", &mio::hideEditorUi},
        {"sin_marca_copia", &mio::noCopyMark},
        {"verificar_sin_jugar", &mio::verifyHack},
        {"zoom_sin_limite", &mio::zoomBypass},
        {"modo_estructura", &mio::layoutMode},
        {"estela_suave", &mio::smoothEditorTrail},
        {"zoom_en_prueba", &mio::playtestZoom},
        {"botones_sin_limite", &mio::toolboxBypass},
        {"arreglo_reaparicion", &mio::respawnLagFix},
        {"reaparicion_fotogramas", nullptr, nullptr, &mio::respawnLagFrames},
        {"decimales", nullptr, nullptr, &mio::accurateDecimals},
        {"esquina_indicador", nullptr, nullptr, &mio::indicatorCorner},
        {"reverberacion_tipo", nullptr, nullptr, &mio::reverbPreset},
        {"teclas_startpos", nullptr, nullptr, &mio::switcherKeys},
        {"velocidad_final", nullptr, nullptr, nullptr, &mio::completeSpeed},
        {"indicador_tamano", nullptr, nullptr, nullptr, &mio::indicatorSize},
        {"indicador_opacidad", nullptr, nullptr, nullptr, &mio::indicatorOpacity},
        {"caja_grosor", nullptr, nullptr, nullptr, &mio::boxThickness},
        {"caja_relleno", nullptr, nullptr, nullptr, &mio::boxFill},
        {"particulas_solo_nivel", nullptr, &mio::particlesOnlyInLevel},
        {"dual_invertido", nullptr, &mio::dualInvert},
        {"caja_jugador", nullptr, &mio::boxPlayer},
        {"caja_al_morir", nullptr, &mio::boxOnlyDeath},
        {"startpos_modo", nullptr, &mio::smartMode},
        {"startpos_velocidad", nullptr, &mio::smartSpeed},
        {"startpos_mini", nullptr, &mio::smartMini},
        {"startpos_dual", nullptr, &mio::smartDual},
        {"startpos_texto", nullptr, &mio::switcherLabel},
        {"ver_trayectoria", &mio::showTrajectory},
        {"trayectoria_pasos", nullptr, nullptr, &mio::trajectorySteps},
        {"juego_0135", nullptr, nullptr, &mio::gameChoices[0]},
        {"juego_0174", nullptr, nullptr, &mio::gameChoices[1]},
        {"juego_0071", nullptr, nullptr, &mio::gameChoices[2]},
        {"juego_0249", nullptr, nullptr, &mio::gameChoices[3]},
        {"juego_0060", nullptr, nullptr, &mio::gameChoices[4]},
        {"juego_0140", nullptr, nullptr, &mio::gameChoices[5]},
        {"juego_0072", nullptr, nullptr, &mio::gameChoices[6]},
        {"juego_0090", nullptr, nullptr, &mio::gameChoices[7]},
        {"juego_0126", nullptr, nullptr, &mio::gameChoices[8]},
        {"juego_0177", nullptr, nullptr, &mio::gameChoices[9]},
        {"juego_0176", nullptr, nullptr, &mio::gameChoices[10]},
        {"juego_0191", nullptr, nullptr, &mio::gameChoices[11]},
        {"clic_entre_cuadros", &mio::clickBetweenFrames},
        {"extrapolar_cuadros", &mio::frameExtrapolation},
        {"editar_niveles", &mio::levelEdit},
        {"editor_extendido", &mio::editorExtension},
        {"mejora_macros", &mio::macroBuff},
        {"macro_ignorar", nullptr, &mio::macroIgnoreInputs},
        {"fps_activo", &mio::fpsBypass},
        {"tps_activo", &mio::tpsBypass},
        {"tono_activo", &mio::pitchShift},
        {"delta_fijo", &mio::lockDelta},
        {"audio_velocidad_activo", &mio::audioSpeed},
        {"audio_igualar", &mio::audioSync},
        {"delta_tiempo_real", &mio::realTime},
        {"delta_igualar_tps", &mio::syncTps},
        {"fps_valor", nullptr, nullptr, nullptr, &mio::fpsValue},
        {"tps_valor", nullptr, nullptr, nullptr, &mio::tpsValue},
        {"velocidad_valor", nullptr, nullptr, nullptr, &mio::speedValue},
        {"tono_valor", nullptr, nullptr, nullptr, &mio::pitchValue},
        {"audio_velocidad_valor", nullptr, nullptr, nullptr, &mio::audioValue},
        {"delta_valor", nullptr, nullptr, nullptr, &mio::lockValue},
        {"macro_correccion", nullptr, nullptr, &mio::macroFix},
        {"noclip_p1", nullptr, &mio::noclipPlayer1},
        {"noclip_p2", nullptr, &mio::noclipPlayer2},
        {"tinte", nullptr, &mio::tintOnDeath},
        {"tinte_rojo", nullptr, nullptr, nullptr, &mio::tintColor[0]},
        {"tinte_verde", nullptr, nullptr, nullptr, &mio::tintColor[1]},
        {"tinte_azul", nullptr, nullptr, nullptr, &mio::tintColor[2]},
        {"tinte_opacidad", nullptr, nullptr, nullptr, &mio::tintOpacity},
        {"tinte_desvanecer", nullptr, nullptr, nullptr, &mio::tintFade},
        {"maximizar", nullptr, &mio::maximizeOnStart},
        {"menu_centrado", nullptr, &mio::centerMenu},
        {"ex_jukeboxicon", nullptr, &mio::jukeboxIcon},
        {"ex_boxeditor", nullptr, &mio::boxEditor},
        {"ex_startbuttons", nullptr, &mio::startButtons},
        {"ex_menublur", nullptr, &mio::menuBlur},
        {"ex_blurradius", nullptr, nullptr, nullptr, &mio::blurRadius},
        {"ex_menulayout", nullptr, nullptr, &mio::menuLayout},
        {"ex_boxpassable", nullptr, &mio::boxPassable},
        {"ex_boxtriggers", nullptr, &mio::boxTriggers},
        {"ex_boxinner", nullptr, &mio::boxInner},
        {"ex_boxrotated", nullptr, &mio::boxRotated},
        {"ex_boxtrail", nullptr, &mio::boxTrail},
        {"ex_boxculprit", nullptr, &mio::boxCulprit},
        {"ex_startresetcamera", nullptr, &mio::startResetCamera},
        {"ex_startdelay", nullptr, nullptr, nullptr, &mio::startDelay},
        {"ex_startlabelscale", nullptr, nullptr, nullptr, &mio::startLabelScale},
        {"ex_startlabelalpha", nullptr, nullptr, nullptr, &mio::startLabelAlpha},
        {"ex_startlabelfade", nullptr, nullptr, nullptr, &mio::startLabelFade},
        {"ex_boxtraillength", nullptr, nullptr, &mio::boxTrailLength},
        {"ex_texto_startpos_0", nullptr, nullptr, nullptr, &mio::startLabelColor[0]},
        {"ex_texto_startpos_1", nullptr, nullptr, nullptr, &mio::startLabelColor[1]},
        {"ex_texto_startpos_2", nullptr, nullptr, nullptr, &mio::startLabelColor[2]},
        {"ex_safefreezeattempts", nullptr, &mio::safeFreezeAttempts},
        {"ex_safefreezejumps", nullptr, &mio::safeFreezeJumps},
        {"ex_safewarn", nullptr, &mio::safeWarn},
        {"ex_shortthousands", nullptr, &mio::shortThousands},
        {"ex_autokillbypercent", nullptr, &mio::autoKillByPercent},
        {"ex_autokillbytime", nullptr, &mio::autoKillByTime},
        {"ex_stephold", nullptr, &mio::stepHold},
        {"ex_showminutes", nullptr, &mio::showMinutes},
        {"ex_boxcustom", nullptr, &mio::boxCustom},
        {"ex_onlycheating", nullptr, &mio::onlyCheating},
        {"ex_tapfill", nullptr, &mio::tapFill},
        {"ex_autokilltime", nullptr, nullptr, nullptr, &mio::autoKillTime},
        {"ex_stepdelay", nullptr, nullptr, nullptr, &mio::stepDelay},
        {"ex_recordend", nullptr, nullptr, nullptr, &mio::recordEnd},
        {"ex_stepspeed", nullptr, nullptr, &mio::stepSpeed},
        {"ex_tapstroke", nullptr, nullptr, &mio::tapStroke},
        {"ex_caja_0_0", nullptr, nullptr, nullptr, &mio::boxColors[0][0]},
        {"ex_caja_0_1", nullptr, nullptr, nullptr, &mio::boxColors[0][1]},
        {"ex_caja_0_2", nullptr, nullptr, nullptr, &mio::boxColors[0][2]},
        {"ex_caja_1_0", nullptr, nullptr, nullptr, &mio::boxColors[1][0]},
        {"ex_caja_1_1", nullptr, nullptr, nullptr, &mio::boxColors[1][1]},
        {"ex_caja_1_2", nullptr, nullptr, nullptr, &mio::boxColors[1][2]},
        {"ex_caja_2_0", nullptr, nullptr, nullptr, &mio::boxColors[2][0]},
        {"ex_caja_2_1", nullptr, nullptr, nullptr, &mio::boxColors[2][1]},
        {"ex_caja_2_2", nullptr, nullptr, nullptr, &mio::boxColors[2][2]},
        {"ex_caja_3_0", nullptr, nullptr, nullptr, &mio::boxColors[3][0]},
        {"ex_caja_3_1", nullptr, nullptr, nullptr, &mio::boxColors[3][1]},
        {"ex_caja_3_2", nullptr, nullptr, nullptr, &mio::boxColors[3][2]},
        {"ex_caja_4_0", nullptr, nullptr, nullptr, &mio::boxColors[4][0]},
        {"ex_caja_4_1", nullptr, nullptr, nullptr, &mio::boxColors[4][1]},
        {"ex_caja_4_2", nullptr, nullptr, nullptr, &mio::boxColors[4][2]},
        {"ex_caja_5_0", nullptr, nullptr, nullptr, &mio::boxColors[5][0]},
        {"ex_caja_5_1", nullptr, nullptr, nullptr, &mio::boxColors[5][1]},
        {"ex_caja_5_2", nullptr, nullptr, nullptr, &mio::boxColors[5][2]},
        {"ex_caja_6_0", nullptr, nullptr, nullptr, &mio::boxColors[6][0]},
        {"ex_caja_6_1", nullptr, nullptr, nullptr, &mio::boxColors[6][1]},
        {"ex_caja_6_2", nullptr, nullptr, nullptr, &mio::boxColors[6][2]},
        {"ex_caja_7_0", nullptr, nullptr, nullptr, &mio::boxColors[7][0]},
        {"ex_caja_7_1", nullptr, nullptr, nullptr, &mio::boxColors[7][1]},
        {"ex_caja_7_2", nullptr, nullptr, nullptr, &mio::boxColors[7][2]},
        {"ex_clicksounds", &mio::clickSounds},
        {"ex_clickreleases", nullptr, &mio::clickReleases},
        {"ex_clickvolume", nullptr, nullptr, &mio::clickVolume},
        {"ex_recordfps", nullptr, nullptr, &mio::recordFps},
        {"ex_recordbitrate", nullptr, nullptr, &mio::recordBitrate},
        {"ex_recordcodec", nullptr, nullptr, &mio::recordCodec},
        {"ex_recordwidth", nullptr, nullptr, &mio::recordWidth},
        {"ex_recordheight", nullptr, nullptr, &mio::recordHeight},
        {"ex_menuscale", nullptr, nullptr, &mio::menuScale},
        {"ex_menufont", nullptr, nullptr, &mio::menuFont},
        {"ex_showtaps", &mio::showTaps},
        {"ex_showcoins", &mio::showCoins},
        {"ex_legacypulse", &mio::legacyPulse},
        {"ex_legacyreverse", &mio::legacyReverse},
        {"ex_showtriggers", &mio::showTriggers},
        {"ex_ballrotation", &mio::ballRotation},
        {"ex_compacteditor", &mio::compactEditor},
        {"ex_compactcomments", &mio::compactComments},
        {"ex_customwave", &mio::customWave},
        {"ex_legacytrail", &mio::legacyTrail},
        {"ex_matchfonts", &mio::matchFonts},
        {"ex_nodonotflip", &mio::noDoNotFlip},
        {"ex_songbypass", &mio::songBypass},
        {"ex_editorwave", &mio::editorWave},
        {"ex_hidetriggers", &mio::hideTriggers},
        {"ex_ballvariation", nullptr, &mio::ballVariation},
        {"ex_legacypulsefixed", nullptr, &mio::legacyPulseFixed},
        {"ex_wavepulse", nullptr, &mio::wavePulse},
        {"ex_waverainbow", nullptr, &mio::waveRainbow},
        {"ex_waveowncolor", nullptr, &mio::waveOwnColor},
        {"ex_waveoutline", nullptr, &mio::waveOutline},
        {"ex_legacypulserate", nullptr, nullptr, nullptr, &mio::legacyPulseRate},
        {"ex_wavescale", nullptr, nullptr, nullptr, &mio::waveScale},
        {"ex_wavespeed", nullptr, nullptr, nullptr, &mio::waveSpeed},
        {"ex_wavesaturation", nullptr, nullptr, nullptr, &mio::waveSaturation},
        {"ex_wavevalue", nullptr, nullptr, nullptr, &mio::waveValue},
        {"ex_wavestroke", nullptr, nullptr, nullptr, &mio::waveStroke},
        {"ex_tapscale", nullptr, nullptr, nullptr, &mio::tapScale},
        {"ex_waveblur", nullptr, nullptr, &mio::waveBlur},
        {"ex_trailpoints", nullptr, nullptr, &mio::trailPoints},
        {"ex_tapopacity", nullptr, nullptr, &mio::tapOpacity},
        {"ex_wavecolor_0", nullptr, nullptr, nullptr, &mio::waveColor[0]},
        {"ex_wavecolor_1", nullptr, nullptr, nullptr, &mio::waveColor[1]},
        {"ex_wavecolor_2", nullptr, nullptr, nullptr, &mio::waveColor[2]},
        {"ex_waveoutlinecolor_0", nullptr, nullptr, nullptr, &mio::waveOutlineColor[0]},
        {"ex_waveoutlinecolor_1", nullptr, nullptr, nullptr, &mio::waveOutlineColor[1]},
        {"ex_waveoutlinecolor_2", nullptr, nullptr, nullptr, &mio::waveOutlineColor[2]},
        {"ex_tapcolor_0", nullptr, nullptr, nullptr, &mio::tapColor[0]},
        {"ex_tapcolor_1", nullptr, nullptr, nullptr, &mio::tapColor[1]},
        {"ex_tapcolor_2", nullptr, nullptr, nullptr, &mio::tapColor[2]},
        {"ex_alwaystrail", &mio::alwaysTrail},
        {"ex_forceghost", &mio::forceGhost},
        {"ex_noghost", &mio::noGhost},
        {"ex_notrail", &mio::noTrail},
        {"ex_notrailbehindwave", &mio::noTrailBehindWave},
        {"ex_solidwave", &mio::solidWave},
        {"ex_waveondeath", &mio::waveOnDeath},
        {"ex_lockcursor", &mio::lockCursor},
        {"ex_clickteleport", &mio::clickTeleport},
        {"ex_pausecountdown", &mio::pauseCountdown},
        {"ex_randomseed", &mio::randomSeed},
        {"ex_noclipaccuracyon", nullptr, &mio::noclipAccuracyOn},
        {"ex_noclipdeathon", nullptr, &mio::noclipDeathOn},
        {"ex_wavepersist", nullptr, &mio::wavePersist},
        {"ex_seedconstant", nullptr, &mio::seedConstant},
        {"ex_pausa_segundos", nullptr, nullptr, nullptr, &mio::pauseSeconds},
        {"ex_semilla", nullptr, nullptr, &mio::seedValue},
        {"ex_noclip_precision", nullptr, nullptr, nullptr, &mio::noclipAccuracyLimit},
        {"ex_noclip_muertes", nullptr, nullptr, &mio::noclipDeathLimit},
        {"ex_showspamcomments", &mio::showSpamComments},
        {"ex_unlockpaths", &mio::unlockPaths},
        {"ex_mutedeathaudio", &mio::muteDeathAudio},
        {"ex_mutelevelsfx", &mio::muteLevelSfx},
        {"ex_muterewards", &mio::muteRewards},
        {"ex_noendshake", &mio::noEndShake},
        {"ex_nomusicfadeout", &mio::noMusicFadeOut},
        {"ex_nosquish", &mio::noSquish},
        {"ex_nospiderdash", &mio::noSpiderDash},
        {"ex_novehicleparticles", &mio::noVehicleParticles},
        {"ex_showtotalattempts", &mio::showTotalAttempts},
        {"ex_transitionspeed", &mio::transitionSpeed},
        {"ex_transparentlists", &mio::transparentLists},
        {"ex_allpassable", &mio::allPassable},
        {"ex_confirmfullreset", &mio::confirmFullReset},
        {"ex_confirmpractice", &mio::confirmPractice},
        {"ex_confirmrestart", &mio::confirmRestart},
        {"ex_freezeattempts", &mio::freezeAttempts},
        {"ex_instantmirror", &mio::instantMirror},
        {"ex_nocheckpointdelay", &mio::noCheckpointDelay},
        {"ex_stopondeath", &mio::stopOnDeath},
        {"ex_zeropractice", &mio::zeroPractice},
        {"ex_resetpercentonsave", &mio::resetPercentOnSave},
        {"ex_transicion_valor", nullptr, nullptr, nullptr, &mio::transitionValue},
        {"ex_parar_plataforma", nullptr, &mio::stopOnDeathPlatformer},
        {"ex_confirmar_salida_practica", nullptr, &mio::confirmExitPractice},
        {"tema_acento_rojo", nullptr, nullptr, nullptr, &mio::themeAccent[0]},
        {"tema_acento_verde", nullptr, nullptr, nullptr, &mio::themeAccent[1]},
        {"tema_acento_azul", nullptr, nullptr, nullptr, &mio::themeAccent[2]},
        {"tema_fondo_rojo", nullptr, nullptr, nullptr, &mio::themeBackground[0]},
        {"tema_fondo_verde", nullptr, nullptr, nullptr, &mio::themeBackground[1]},
        {"tema_fondo_azul", nullptr, nullptr, nullptr, &mio::themeBackground[2]},
        {"tema_texto_rojo", nullptr, nullptr, nullptr, &mio::themeText[0]},
        {"tema_texto_verde", nullptr, nullptr, nullptr, &mio::themeText[1]},
        {"tema_texto_azul", nullptr, nullptr, nullptr, &mio::themeText[2]},
        {"tema_casilla_rojo", nullptr, nullptr, nullptr, &mio::themeFrame[0]},
        {"tema_casilla_verde", nullptr, nullptr, nullptr, &mio::themeFrame[1]},
        {"tema_casilla_azul", nullptr, nullptr, nullptr, &mio::themeFrame[2]},
    };

    std::string serialize() {
        std::string text;
        for (const Entry& entry : entries) {
            text += entry.key;
            text += '=';
            if (entry.shared) text += entry.shared->load() ? "1" : "0";
            else if (entry.flag) text += *entry.flag ? "1" : "0";
            else if (entry.number) text += std::to_string(*entry.number);
            else text += std::to_string(*entry.decimal);
            text += '\n';
        }
        return text;
    }

    std::string saved;
    std::string reported;

    void reportLines(const std::string& text, const std::string& before, const char* title) {
        size_t start = 0;
        while (start < text.size()) {
            const size_t end = text.find('\n', start);
            const std::string line = text.substr(start, end - start);
            const bool fresh = before.empty() ? line.size() < 2 || line.compare(line.size() - 2, 2, "=1") == 0
                                              : before.find(line + "\n") == std::string::npos;
            if (fresh) mio::log("%s: %s", title, line.c_str());
            start = end + 1;
        }
    }

}

namespace mio {

    void loadSettings() {
        if (FILE* file = std::fopen(path, "r")) {
            char line[128];
            while (std::fgets(line, sizeof(line), file)) {
                char* value = std::strchr(line, '=');
                if (!value) continue;
                *value++ = '\0';
                for (const Entry& entry : entries) {
                    if (std::strcmp(entry.key, line) != 0) continue;
                    if (entry.shared) *entry.shared = std::atoi(value) != 0;
                    else if (entry.flag) *entry.flag = std::atoi(value) != 0;
                    else if (entry.number) *entry.number = std::atoi(value);
                    else *entry.decimal = static_cast<float>(std::atof(value));
                }
            }
            std::fclose(file);
        }
        saved = serialize();
        reported = saved;
        reportLines(saved, "", "activada al arrancar");
    }

    bool applySetting(const char* key, const char* value) {
        for (const Entry& entry : entries) {
            if (std::strcmp(entry.key, key) != 0) continue;
            if (entry.shared) *entry.shared = std::atoi(value) != 0;
            else if (entry.flag) *entry.flag = std::atoi(value) != 0;
            else if (entry.number) *entry.number = std::atoi(value);
            else *entry.decimal = static_cast<float>(std::atof(value));
            return true;
        }
        return false;
    }

    void reportChanges() {
        const std::string text = serialize();
        if (text == reported) return;
        reportLines(text, reported, "cambiado en el menu");
        reported = text;
    }

    void saveSettings() {
        std::string text = serialize();
        if (text == saved) return;
        CreateDirectoryW(L"Mio", nullptr);
        if (FILE* file = std::fopen(path, "w")) {
            std::fputs(text.c_str(), file);
            std::fclose(file);
            saved = text;
        }
    }

}
