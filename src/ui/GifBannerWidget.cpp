#include "ui/GifBannerWidget.h"

#include <QCoreApplication>
#include <QDir>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>

namespace csg::ui {

namespace {

constexpr int kBannerHeight = 68;
constexpr int kInnerPadding = 6;
constexpr int kSpawnIntervalMs = 2400; // Spawn a new GIF every ~2.4 seconds
constexpr std::size_t kMaxActiveSprites = 12;

QStringList discoverGifFiles() {
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidateDirs = {
        QDir(appDir).filePath("banners"),
        QDir(appDir).filePath("resources/banners"),
        QDir::current().filePath("resources/banners")
    };

    for (const QString& dirPath : candidateDirs) {
        QDir dir(dirPath);
        if (!dir.exists()) {
            continue;
        }
        const QStringList files = dir.entryList({"*.gif", "*.GIF"}, QDir::Files, QDir::Name);
        if (!files.isEmpty()) {
            QStringList fullPaths;
            for (const QString& f : files) {
                fullPaths.append(dir.absoluteFilePath(f));
            }
            return fullPaths;
        }
    }
    return {};
}

} // namespace

GifBannerWidget::GifBannerWidget(QWidget* parent) : QWidget(parent) {
    setFixedHeight(kBannerHeight);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    scrollTimer_.setInterval(16); // ~60 FPS smooth marquee scroll
    connect(&scrollTimer_, &QTimer::timeout, this, &GifBannerWidget::onScrollTick);

    spawnTimer_.setInterval(kSpawnIntervalMs);
    connect(&spawnTimer_, &QTimer::timeout, this, &GifBannerWidget::onSpawnTick);

    loadBannersFromDefaultPaths();
}

GifBannerWidget::~GifBannerWidget() {
    stopAllMovies();
}


void GifBannerWidget::loadBannersFromDefaultPaths() {
    stopAllMovies();
    movies_.clear();
    activeSprites_.clear();
    nextMovieIndex_ = 0;

    const QStringList paths = discoverGifFiles();
    for (const QString& path : paths) {
        auto movie = std::make_unique<QMovie>(path);
        if (movie->isValid()) {
            movie->setCacheMode(QMovie::CacheAll);
            connect(movie.get(), &QMovie::frameChanged, this, [this]() {
                update();
            });
            movies_.push_back(std::move(movie));
        }
    }

    if (movies_.empty()) {
        // Requirement: if no GIFs are present, do not run or show anything.
        setVisible(false);
        return;
    }

    setVisible(true);
    if (isVisible()) {
        startAllMovies();
        spawnNextSprite(static_cast<qreal>(std::max(width(), 600)));
        scrollTimer_.start();
        spawnTimer_.start();
    }
}

void GifBannerWidget::startAllMovies() {
    for (auto& m : movies_) {
        if (m) {
            m->start();
        }
    }
}

void GifBannerWidget::stopAllMovies() {
    scrollTimer_.stop();
    spawnTimer_.stop();
    for (auto& m : movies_) {
        if (m) {
            m->stop();
        }
    }
}

int GifBannerWidget::spriteWidthForMovie(int movieIndex) const {
    if (movieIndex < 0 || movieIndex >= static_cast<int>(movies_.size())) {
        return 80;
    }
    const QPixmap frame = movies_[static_cast<std::size_t>(movieIndex)]->currentPixmap();
    if (!frame.isNull() && frame.height() > 0) {
        const int targetH = kBannerHeight - kInnerPadding * 2;
        return std::max(24, (frame.width() * targetH) / frame.height());
    }
    return 80;
}

void GifBannerWidget::spawnNextSprite(qreal startX) {
    if (movies_.empty() || activeSprites_.size() >= kMaxActiveSprites) {
        return;
    }

    // Avoid overlapping the rightmost sprite if the window is very narrow.
    if (!activeSprites_.empty()) {
        const auto& last = activeSprites_.back();
        const int lastW = spriteWidthForMovie(last.movieIndex);
        if (last.x + lastW + 40.0 > startX) {
            return;
        }
    }

    ActiveSprite sprite{};
    sprite.movieIndex = nextMovieIndex_;
    sprite.x = startX;
    activeSprites_.push_back(sprite);

    nextMovieIndex_ = (nextMovieIndex_ + 1) % static_cast<int>(movies_.size());
}

void GifBannerWidget::onSpawnTick() {
    if (movies_.empty()) {
        spawnTimer_.stop();
        return;
    }
    spawnNextSprite(static_cast<qreal>(width()));
}

void GifBannerWidget::onScrollTick() {
    if (movies_.empty()) {
        scrollTimer_.stop();
        return;
    }

    for (auto& s : activeSprites_) {
        s.x -= speedPxPerTick_;
    }

    activeSprites_.erase(
        std::remove_if(activeSprites_.begin(), activeSprites_.end(), [this](const ActiveSprite& s) {
            return s.x + spriteWidthForMovie(s.movieIndex) < 0.0;
        }),
        activeSprites_.end());

    if (activeSprites_.empty()) {
        spawnNextSprite(static_cast<qreal>(width()));
    }

    update();
}

void GifBannerWidget::paintEvent(QPaintEvent*) {
    if (movies_.empty()) {
        return;
    }

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QRectF bounds = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath clipPath;
    clipPath.addRoundedRect(bounds, 10.0, 10.0);

    p.setBrush(QColor("#ffffff"));
    p.setPen(QPen(QColor("#e2e5ea"), 1.0));
    p.drawPath(clipPath);

    p.setClipPath(clipPath);

    const int targetH = kBannerHeight - kInnerPadding * 2;
    for (const auto& s : activeSprites_) {
        if (s.movieIndex < 0 || s.movieIndex >= static_cast<int>(movies_.size())) {
            continue;
        }
        const QPixmap frame = movies_[static_cast<std::size_t>(s.movieIndex)]->currentPixmap();
        if (!frame.isNull() && frame.height() > 0) {
            const int targetW = std::max(24, (frame.width() * targetH) / frame.height());
            const QRectF dst(s.x, static_cast<qreal>(kInnerPadding), static_cast<qreal>(targetW), static_cast<qreal>(targetH));
            p.drawPixmap(dst, frame, QRectF(frame.rect()));
        }
    }
}

void GifBannerWidget::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    if (!movies_.empty()) {
        startAllMovies();
        if (activeSprites_.empty()) {
            spawnNextSprite(static_cast<qreal>(std::max(width(), 600)));
        }
        if (!scrollTimer_.isActive()) {
            scrollTimer_.start();
        }
        if (!spawnTimer_.isActive()) {
            spawnTimer_.start();
        }
    }
}

void GifBannerWidget::hideEvent(QHideEvent* event) {
    QWidget::hideEvent(event);
    stopAllMovies();
}

} // namespace csg::ui
