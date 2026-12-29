#pragma once

#include <QMovie>
#include <QStringList>
#include <QTimer>
#include <QWidget>

#include <memory>
#include <vector>

namespace csg::ui {

// Animated right-to-left scrolling multi-GIF banner (spawns a new GIF every few seconds
// so multiple GIFs parade across simultaneously).
// Automatically hides itself and uses zero timers if no GIF files are found.
class GifBannerWidget : public QWidget {
    Q_OBJECT

public:
    explicit GifBannerWidget(QWidget* parent = nullptr);
    ~GifBannerWidget() override;

    void loadBannersFromDefaultPaths();
    [[nodiscard]] bool hasBanners() const noexcept { return !movies_.empty(); }

protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private slots:
    void onScrollTick();
    void onSpawnTick();

private:
    struct ActiveSprite {
        int movieIndex = 0;
        qreal x = 0.0;
    };

    void startAllMovies();
    void stopAllMovies();
    void spawnNextSprite(qreal startX);
    [[nodiscard]] int spriteWidthForMovie(int movieIndex) const;

    std::vector<std::unique_ptr<QMovie>> movies_;
    std::vector<ActiveSprite> activeSprites_;
    int nextMovieIndex_ = 0;
    qreal speedPxPerTick_ = 1.6;
    QTimer scrollTimer_;
    QTimer spawnTimer_;
};

} // namespace csg::ui
