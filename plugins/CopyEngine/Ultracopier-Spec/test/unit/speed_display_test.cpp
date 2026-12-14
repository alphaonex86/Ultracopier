// In-process unit test of the Oxygen theme's speed display: the speed bar scale above 1GB/s,
// the speed/pause state in the window title, and their reset when the transfer ends.
// Drives the REAL Themes widget; see cases/oxygen_speed_display.py.
#include "interface.h"
#include "../../../../../interface/FacilityInterface.h"
#include <QApplication>
#include <QColor>
#include <QLabel>
#include <QProgressBar>
#include <cstdio>
#include <string>
#include <vector>

class StubFacility : public FacilityInterface {
public:
    void retranslate() override {}
    std::string sizeToString(const double &) const override { return std::string("SIZE"); }
    std::string sizeUnitToString(const Ultracopier::SizeUnit &) const override { return std::string(); }
    std::string translateText(const std::string &t) const override { return t; }
    std::string speedToString(const double &speed) const override { return std::to_string((uint64_t)speed) + "B/s"; }
    Ultracopier::TimeDecomposition secondsToTimeDecomposition(const uint32_t &) const override { return Ultracopier::TimeDecomposition(); }
    bool haveFunctionality(const std::string &) const override { return false; }
    std::string callFunctionality(const std::string &, const std::vector<std::string> &) override { return std::string(); }
    std::string simplifiedRemainingTime(const uint32_t &) const override { return std::string(); }
    std::string ultimateUrl() const override { return std::string(); }
    std::string softwareName() const override { return std::string("test"); }
    bool isUltimate() const override { return false; }
    bool isIllegal() const override { return false; }
    void *prepareOpusAudio(const std::string &, QBuffer &) const override { return nullptr; }
};

static int g_checks = 0, g_fail = 0;
static void check(bool cond, const std::string &msg) {
    ++g_checks;
    if (!cond) { ++g_fail; std::fprintf(stderr, "  FAIL: %s\n", msg.c_str()); }
}
static void checkTitle(const Themes &t, const char *expected) {
    check(t.windowTitle() == QString(expected),
          std::string("title \"") + t.windowTitle().toStdString() + "\", expected \"" + expected + "\"");
}

static Themes *makeTheme(StubFacility *f, bool progressionInTitle) {
    // comboBox_copyEnd 1 = never close, so the Idle state stays observable
    return new Themes(
        /*alwaysOnTop*/false, progressionInTitle,
        QColor(Qt::blue), QColor(Qt::green), QColor(Qt::gray),
        /*showDualProgression*/false, /*comboBox_copyEnd*/1,
        /*speedWithProgressBar*/true, /*currentSpeed*/0, /*checkBoxShowSpeed*/false,
        f, /*moreButtonPushed*/false, /*minimizeToSystray*/false, /*startMinimized*/false,
        /*savePosition*/false, /*generalMargin*/0, /*generalSpacing*/0, /*fileProgression*/0);
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    StubFacility f;
    const uint64_t GiB = 1024ULL * 1024 * 1024;

    Themes *t = makeTheme(&f, true);
    QLabel *label = t->findChild<QLabel *>("currentSpeed");
    QProgressBar *bar = t->findChild<QProgressBar *>("progressBarCurrentSpeed");
    if (label == nullptr || bar == nullptr) {
        std::fprintf(stderr, "  FAIL: speed widgets not found\n");
        return 1;
    }
    t->actionInProgess(Ultracopier::Copying);
    t->setGeneralProgression(50, 100);
    checkTitle(*t, "Transfer 50% of SIZE - test");

    t->detectedSpeed(1000);
    checkTitle(*t, "Transfer 50% of SIZE (1000B/s) - test");
    check(label->text() == "1000B/s", "label shows the speed even when the bar is displayed");
    check(bar->format() == "1000B/s", "bar text shows the speed");
    #ifdef Q_OS_MAC
    check(!label->isHidden(), "macOS: label visible next to the bar (QMacStyle draws no bar text)");
    #else
    check(label->isHidden(), "label hidden when the bar shows the speed");
    #endif
    check(!bar->isHidden(), "bar visible");

    // above 1GB/s the bar must still tell 3GiB/s from 6GiB/s
    t->detectedSpeed(6 * GiB);
    t->detectedSpeed(3 * GiB);
    check(bar->maximum() == 2 * bar->value(),
          "bar at 3GiB/s is half of its 6GiB/s peak, got " + std::to_string(bar->value()) + "/" + std::to_string(bar->maximum()));
    t->detectedSpeed(UINT64_MAX);
    check(bar->value() > 0 && bar->value() == bar->maximum(), "huge speed stays in the int range of the bar");

    t->isInPause(true);
    checkTitle(*t, "Transfer 50% of SIZE (Pause) - test");
    check(label->text() == "Pause" && bar->format() == "Pause", "pause shown in place of the stale speed");
    check(bar->value() == 0, "bar empty while paused");
    t->isInPause(false);
    checkTitle(*t, "Transfer 50% of SIZE - test");

    t->detectedSpeed(2000);
    t->isInPause(false);
    checkTitle(*t, "Transfer 50% of SIZE (2000B/s) - test");
    t->actionInProgess(Ultracopier::Idle);
    checkTitle(*t, "Transfer 50% of SIZE - test");
    check(bar->value() == 0 && label->text() == "0B/s", "speed reset when the transfer ends");

    t->forceCopyMode(Ultracopier::Move);
    checkTitle(*t, "Move 50% of SIZE - test");
    delete t;

    t = makeTheme(&f, false);
    t->actionInProgess(Ultracopier::Copying);
    t->setGeneralProgression(50, 100);
    t->detectedSpeed(1000);
    t->forceCopyMode(Ultracopier::Copy);
    checkTitle(*t, "Copy - test");
    delete t;

    std::fprintf(stdout, "== oxygen speed display: %d checks, %d failure(s) ==\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
