#include "reversepoll-overlay.hpp"
#include "reversepoll-render.hpp"
#include "reversepoll-state.hpp"

#include <QApplication>
#include <QFontDatabase>
#include <cstdio>

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    reversepoll_overlay_init();
    const auto& source = reversepoll_overlay_source;
    if (!(source.output_flags & OBS_SOURCE_VIDEO)
        || !(source.output_flags & OBS_SOURCE_CUSTOM_DRAW)
        || !source.video_render || !source.create || !source.destroy) return 1;
    // Exercise data/render separately: the live callback requires an OBS GPU context.
    static_assert(ReversePollOverlayWidth * 16 == ReversePollOverlayHeight * 9);
    auto& state = ReversePollState::instance();
    if (!QFontDatabase::families().contains("Inter")) return 10;
    if (reversePollCompactNumber(999) != "999" || reversePollCompactNumber(1000) != "1K"
        || reversePollCompactNumber(12400) != "12.4K" || reversePollCompactNumber(1200000) != "1.2M") return 11;
    Q_EMIT state.api()->activeQuestionsReady({{"overlay-test", "Viewer", "Visible question", "new", ""}});
    for (int alpha : {0, 128, 255}) {
        state.setBackgroundAlpha(alpha);
        const auto snapshot = state.snapshot();
        if (snapshot.questions.size() != 1) return 3;
        const auto image = renderReversePoll(snapshot, ReversePollOverlayWidth, ReversePollOverlayHeight);
        if (image.width() * 16 != image.height() * 9) return 2;
        if (image.pixelColor(12, 25).alpha() != alpha) return 4;
        bool visibleText = false;
        for (int y = 18; y < 36; ++y)
            for (int x = 18; x < 180; ++x)
                if (image.pixelColor(x, y) == QColor(Qt::white)) visibleText = true;
        if (!visibleText) return 5;
    }
    // All standard icons must have genuinely colored opaque pixels even when
    // card backgrounds are transparent and no color emoji font is installed.
    for (const QString& emoji : {QString::fromUtf8("❤"), QString::fromUtf8("❤️"),
                                 QString::fromUtf8("👍"), QString::fromUtf8("👎"),
                                 QString::fromUtf8("🔥"), QString::fromUtf8("😂"),
                                 QString::fromUtf8("🗿"), QString::fromUtf8("😡")}) {
        auto snapshot = state.snapshot();
        snapshot.backgroundAlpha = 0;
        snapshot.questions[0].reactions = {{emoji, 14286}};
        const auto image = renderReversePoll(snapshot, ReversePollOverlayWidth, ReversePollOverlayHeight);
        int coloredPixels = 0;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x) {
                const QColor color = image.pixelColor(x, y);
                if (color.alpha() > 200 && (color.saturation() > 100
                    || (emoji == QString::fromUtf8("🗿") && color.red() < 200))) ++coloredPixels;
            }
        if (coloredPixels < 30) return 6;
    }
    auto snapshot = state.snapshot();
    snapshot.backgroundAlpha = 224;
    snapshot.questions[0].status = "picked_for_answer";
    snapshot.questions[0].username = QString(300, QChar(0x754c));
    snapshot.questions[0].message = QString(4096, QChar(0x042f));
    snapshot.questions[0].reactions = {{"❤️", 2147483647}, {"👍", 1000}, {"🔥", 99}, {"👎", 999}};
    for (int width : {160, 300, 450, 800}) {
        const auto image = renderReversePoll(snapshot, width, 800);
        if (image.pixelColor(0, 0).alpha() || image.pixelColor(width - 1, 0).alpha()) return 12;
        if (image.pixelColor(7, 50).red() < 200) return 13;
        // The full outline, not just the left stripe, uses project gold.
        if (image.pixelColor(width / 2, 6) != QColor("#FDC700")
            || image.pixelColor(width - 7, 50) != QColor("#FDC700")) return 20;
    }
    snapshot.questions[0].message = "First question";
    snapshot.questions.push_back({"second", "Другой зритель", "Second question", "new", ""});
    snapshot.questions.push_back({"third", "Third viewer", "Third question", "new", ""});
    snapshot.animations = false;
    const auto top = renderReversePoll(snapshot, 450, 800);
    snapshot.overlayScroll = 1;
    const auto scrolled = renderReversePoll(snapshot, 450, 800);
    if (top == scrolled || top.copy(0, 0, 450, 65) != scrolled.copy(0, 0, 450, 65)) return 21;
    state.setQuestions(snapshot.questions);
    state.setOverlayScroll(100);
    if (state.snapshot().overlayScroll != 1) return 22;
    state.setQuestions({snapshot.questions[0]});
    if (state.snapshot().overlayScroll != 0) return 23;
    snapshot.overlayScroll = 0;
    snapshot.animations = true;
    ++snapshot.revision;
    ReversePollAnimator animator;
    const auto first = animator.render(snapshot, 450, 800, 0);
    if (!animator.active() || first.pixelColor(12, 50).alpha()) return 14;
    const auto settled = animator.render(snapshot, 450, 800, 400);
    if (animator.active() || settled != renderReversePoll(snapshot, 450, 800)) return 15;
    std::swap(snapshot.questions[1], snapshot.questions[2]); ++snapshot.revision;
    if (animator.render(snapshot, 450, 800, 410) != settled || !animator.active()) return 16;
    animator.render(snapshot, 450, 800, 800);
    snapshot.questions.clear(); ++snapshot.revision;
    animator.render(snapshot, 450, 800, 810);
    if (!animator.active()) return 17;
    const auto empty = animator.render(snapshot, 450, 800, 1100);
    if (animator.active() || empty != renderReversePoll(snapshot, 450, 800)) return 18;
    snapshot.animations = false;
    if (animator.render(snapshot, 450, 800, 1200) != empty) return 19;
    std::puts("PASS: transparent cards, bundled Inter/color icons, compact counts, narrow/long Unicode, picked state, stable-ID transitions and reduced motion");
    return 0;
}
