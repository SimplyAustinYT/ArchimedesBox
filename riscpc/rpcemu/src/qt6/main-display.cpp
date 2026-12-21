/*
  RPCEmu - An Acorn system emulator

  Copyright (C) 2016-2017 Matthew Howkins

  This program is free software; you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation; either version 2 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program; if not, write to the Free Software
  Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
 */

#include <QDateTime>
#include <QFile>
#include <QPainter>
#include <QRadialGradient>
#include <QTextStream>

#include "main-display.h"
#include "rpc-qt6.h"
#include "rpcemu.h"
#include "vidc20.h"
#include "fdc.h"

MainDisplay::MainDisplay(Emulator &emulator, QWidget *parent)
  : QWidget(parent)
  , emulator(emulator)
  , double_size(VIDC_DOUBLE_NONE)
  , full_screen(false)
{
    assert(pconfig_copy);

    image = new QImage(640, 480, QImage::Format_RGB32);

    // No need to erase to background colour before painting
    this->setAttribute(Qt::WA_OpaquePaintEvent);

    // Hide pointer in mouse hack mode
    if (pconfig_copy->mousehackon)
    {
        this->setCursor(Qt::BlankCursor);
    }

    bezel_load();
    calculate_scaling();
}

/**
 * Archimedes' Box: load the bezel named by ABOX_RPC_BEZEL, with its settings
 * file (the PNG's name with .cfg): "disk_light = x y radius r g b" and
 * "disk_light_image = x y" (the lit light, from <name>.disk.png), as
 * Archimedes' Box's own bezels have.
 */
void MainDisplay::bezel_load()
{
    const QByteArray path = qgetenv("ABOX_RPC_BEZEL");
    if (path.isEmpty() || !bezel.load(QString::fromUtf8(path)))
    {
        bezel = QImage();
        return;
    }
    bezel = bezel.convertToFormat(QImage::Format_ARGB32);

    /* the see-through middle: from the centre outwards along the middle row
       and column, as far as the picture stays see-through */
    const int cx = bezel.width() / 2, cy = bezel.height() / 2;
    auto clear = [this](int x, int y) { return qAlpha(bezel.pixel(x, y)) < 128; };
    if (!clear(cx, cy))
    {
        bezel = QImage();
        return;
    }
    int x0 = cx, x1 = cx, y0 = cy, y1 = cy;
    while (x0 > 0 && clear(x0 - 1, cy)) x0--;
    while (x1 < bezel.width() - 1 && clear(x1 + 1, cy)) x1++;
    while (y0 > 0 && clear(cx, y0 - 1)) y0--;
    while (y1 < bezel.height() - 1 && clear(cx, y1 + 1)) y1++;
    bezel_hole = QRect(QPoint(x0, y0), QPoint(x1, y1));

    QString base = QString::fromUtf8(path);
    base.chop(4);
    QFile cfg(base + ".cfg");
    if (cfg.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        QTextStream in(&cfg);
        while (!in.atEnd())
        {
            const QString line = in.readLine().trimmed();
            const QStringList w = QString(line).replace('=', ' ').split(' ', Qt::SkipEmptyParts);
            if (w.size() >= 7 && w[0] == "disk_light")
            {
                glow_x = w[1].toInt(); glow_y = w[2].toInt(); glow_r = w[3].toInt();
                glow = QColor(w[4].toInt(), w[5].toInt(), w[6].toInt());
            }
            else if (w.size() >= 7 && w[0] == "power_light")
            {
                power_x = w[1].toInt(); power_y = w[2].toInt(); power_r = w[3].toInt();
                power_glow = QColor(w[4].toInt(), w[5].toInt(), w[6].toInt());
            }
            else if (w.size() >= 3 && w[0] == "disk_light_image" && lit.load(base + ".disk.png"))
            {
                lit = lit.convertToFormat(QImage::Format_ARGB32);
                lit_at = QPoint(w[1].toInt(), w[2].toInt());
            }
        }
    }
    if (glow_r > 0)
    {
        connect(&disk_timer, &QTimer::timeout, this, &MainDisplay::disk_light_tick);
        disk_timer.start(40);
    }
}

/** A light's glow round it, in the bezel's pixels */
void MainDisplay::draw_glow(QPainter &painter, QColor colour, int x, int y, int r)
{
    const double sx = (double) this->width() / bezel.width(), sy = (double) this->height() / bezel.height();
    const QPointF c(x * sx, y * sy);
    const double halo = r * 4.0 * sx;
    QRadialGradient g(c, halo);
    QColor in = colour, out = colour;
    in.setAlpha(110);
    out.setAlpha(0);
    g.setColorAt(0, in);
    g.setColorAt(1, out);
    painter.setCompositionMode(QPainter::CompositionMode_Plus);
    painter.setPen(Qt::NoPen);
    painter.setBrush(g);
    painter.drawEllipse(c, halo, halo);
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
}

/** The bezel is drawn in full screen when the screen has its shape */
bool MainDisplay::bezel_active() const
{
    if (!full_screen || bezel.isNull() || this->height() <= 0)
    {
        return false;
    }
    const double screen = (double) this->width() / this->height(), pic = (double) bezel.width() / bezel.height();
    return screen > pic * 0.98 && screen < pic * 1.02;
}

/** The DISK light: on at once while drives are busy, off a moment after */
void MainDisplay::disk_light_tick()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const unsigned int seen = abox_disk_activity;
    if (seen != disk_seen || motoron)
    {
        disk_seen = seen;
        disk_until = now + 250;
    }
    const bool lit_now = now < disk_until;
    if (getenv("ABOX_RPC_DEBUG_LIGHT"))
        fprintf(stderr, "disk light: activity %u lit %d bezel %d\n", seen, (int) lit_now, (int) bezel_active());
    if (lit_now != disk_lit && bezel_active())
    {
        disk_lit = lit_now;
        const double sx = (double) this->width() / bezel.width(), sy = (double) this->height() / bezel.height();
        const int r = glow_r * 5 + (lit.isNull() ? 0 : qMax(lit.width(), lit.height()));
        this->update(QRect((int) ((glow_x - r) * sx), (int) ((glow_y - r) * sy), (int) (2 * r * sx) + 2, (int) (2 * r * sy) + 2));
    }
    disk_lit = lit_now;
}

void MainDisplay::mouseMoveEvent(QMouseEvent *event)
{
    if (terminating)
    {
        return;
    }

    if ((!pconfig_copy->mousehackon && mouse_captured) || full_screen)
    {
        QPoint middle;

        // In mouse capture mode move the mouse back to the middle of the window */
        middle.setX(this->width() / 2);
        middle.setY(this->height() / 2);

        QCursor::setPos(this->mapToGlobal(middle));

        // Calculate relative deltas based on difference from centre of display widget
        int dx = event->position().x() - middle.x();
        int dy = event->position().y() - middle.y();

        emit this->emulator.mouse_move_relative_signal(dx, dy);
    }
    else if (pconfig_copy->mousehackon)
    {
        // Follows host mouse (mousehack) mode
        emit this->emulator.mouse_move_signal(event->position().x(), event->position().y());
    }
}

void MainDisplay::mousePressEvent(QMouseEvent *event)
{
    if (terminating)
    {
        return;
    }

    // Handle turning on mouse capture in capture mouse mode
    if (!pconfig_copy->mousehackon)
    {
        if (!mouse_captured)
        {
            mouse_captured = 1;

            // Hide pointer in mouse capture mode when it's been captured
            this->setCursor(Qt::BlankCursor);

            return;
        }
    }

    if (event->button() & 7)
    {
        emit this->emulator.mouse_press_signal(event->button() & 7);
    }
}

void MainDisplay::mouseReleaseEvent(QMouseEvent *event)
{
    if (terminating)
    {
        return;
    }

    if (event->button() & 7)
    {
        emit this->emulator.mouse_release_signal(event->button() & 7);
    }
}

void MainDisplay::wheelEvent(QWheelEvent *event)
{
    if (terminating)
    {
        return;
    }

    const int dy = event->angleDelta().y();

    emit this->emulator.mouse_wheel_signal(dy);
}

void MainDisplay::paintEvent(QPaintEvent *event)
{
    if (terminating)
    {
        return;
    }

    QPainter painter(this);

    if (full_screen)
    {
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    }
    else
    {
        painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
    }

    const QRect dest = event->rect();
    QRect source;

    switch (double_size)
    {
        case VIDC_DOUBLE_NONE:
            source = dest;
            break;
        case VIDC_DOUBLE_X:
            source = QRect(dest.x() / 2, dest.y(), dest.width() / 2, dest.height());
            break;
        case VIDC_DOUBLE_Y:
            source = QRect(dest.x(), dest.y() / 2, dest.width(), dest.height() / 2);
            break;
        case VIDC_DOUBLE_BOTH:
            source = QRect(dest.x() / 2, dest.y() / 2, dest.width() / 2, dest.height() / 2);
            break;
    }

    if (full_screen && bezel_active())
    {
        /* Archimedes' Box: the game in the bezel's middle, the bezel over it,
           then its DISK light */
        const QRect rect(offset_x, offset_y, scaled_x, scaled_y);
        painter.fillRect(dest, Qt::black);
        painter.drawImage(rect, *image);
        painter.drawPixmap(0, 0, bezel_scaled);
        if (power_r > 0)
        {
            draw_glow(painter, power_glow, power_x, power_y, power_r);
        }
        if (disk_lit)
        {
            const double sx = (double) this->width() / bezel.width(), sy = (double) this->height() / bezel.height();
            if (!lit.isNull())
            {
                painter.drawImage(QRectF(lit_at.x() * sx, lit_at.y() * sy, lit.width() * sx, lit.height() * sy), lit);
            }
            if (glow_r > 0)
            {
                draw_glow(painter, glow, glow_x, glow_y, glow_r);
            }
        }
    }
    else if (full_screen)
    {
        if ((dest.x() < offset_x) || (dest.y() < offset_y))
        {
            painter.fillRect(dest, Qt::black);
        }

        const QRect rect(offset_x, offset_y, scaled_x, scaled_y);
        painter.drawImage(rect, *image);
    }
    else
    {
        painter.drawImage(dest, *image, source);
    }
}

void MainDisplay::resizeEvent(QResizeEvent *)
{
    if (terminating)
    {
        return;
    }

    calculate_scaling();
}

void MainDisplay::get_host_size(int &xsize, int &ysize) const
{
    xsize = this->host_xsize;
    ysize = this->host_ysize;
}

void MainDisplay::set_full_screen(bool full_screen)
{
    this->full_screen = full_screen;

    calculate_scaling();
}

void MainDisplay::update_image(const QImage &img, int yl, int yh, int double_size)
{
    bool recalculate_needed = false;

    if (img.size() != image->size())
    {
        // Re-create image with new size and copy of data
        *(this->image) = img.copy();

        recalculate_needed = true;
    }
    else
    {
        // Copy just the data that has changed
        const void *src = img.scanLine(yl);
        void *dest = image->scanLine(yl);

        const int lines = yh - yl;
        const int bytes = (int) img.bytesPerLine() * lines;

        memcpy(dest, src, (size_t) bytes);
    }

    if (double_size != this->double_size)
    {
        this->double_size = double_size;
        recalculate_needed = true;
    }

    if (recalculate_needed)
    {
        calculate_scaling();
        this->update();
        return;
    }

    // Trigger repaint of changed region
    int width = image->width();
    int ymin = yl;
    int ymax = yh;

    if (double_size & VIDC_DOUBLE_X)
    {
        width *= 2;
    }
    if (double_size & VIDC_DOUBLE_Y)
    {
        ymin *= 2;
        ymax *= 2;
    }

    if (full_screen)
    {
        width = (width * scaled_x) / host_xsize;

        /* For the Pixmap Smoothing to work properly, the height
         * needs to be expanded by one pixel to avoid visual
         * artifacts */
        if (ymin > 0)
        {
            ymin--;
        }
        if (ymax < host_ysize)
        {
            ymax++;
        }

        // calculate 'ymin' rounded down, 'ymax' rounded up
        ymin = (ymin * scaled_y) / host_ysize;
        ymax = ((ymax * scaled_y) + host_ysize - 1) / host_ysize;

        int height = ymax - ymin;
        this->update(offset_x, ymin + offset_y, width, height);
    }
    else
    {
        int height = ymax - ymin;
        this->update(0, ymin, width, height);
    }
}

/**
 * Called to update the image scaling.
 *
 * Called when any of the following change:
 * - Image size
 * - Double-size
 * - Windowed or Full screen
 * - Widget size
 */
void MainDisplay::calculate_scaling()
{
    if (double_size & VIDC_DOUBLE_X)
    {
        host_xsize = image->width() * 2;
    }
    else
    {
        host_xsize = image->width();
    }
    if (double_size & VIDC_DOUBLE_Y)
    {
        host_ysize = image->height() * 2;
    }
    else
    {
        host_ysize = image->height();
    }

    if (full_screen)
    {
        const int widget_x = this->width();
        const int widget_y = this->height();

        if ((widget_x * host_ysize) >= (widget_y * host_xsize))
        {
            scaled_x = (widget_y * host_xsize) / host_ysize;
            scaled_y = widget_y;
        }
        else
        {
            scaled_x = widget_x;
            scaled_y = (widget_x * host_ysize) / host_xsize;
        }

        offset_x = (widget_x - scaled_x) / 2;
        offset_y = (widget_y - scaled_y) / 2;

        /* Archimedes' Box: in a bezel, the game fills its see-through middle */
        if (bezel_active())
        {
            const double sx = (double) widget_x / bezel.width(), sy = (double) widget_y / bezel.height();
            offset_x = (int) (bezel_hole.x() * sx);
            offset_y = (int) (bezel_hole.y() * sy);
            scaled_x = (int) (bezel_hole.width() * sx + 0.999);
            scaled_y = (int) (bezel_hole.height() * sy + 0.999);
            if (bezel_scaled.size() != QSize(widget_x, widget_y))
            {
                bezel_scaled = QPixmap::fromImage(bezel.scaled(widget_x, widget_y, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
            }
        }
    }
}

/**
 * Is the display currently doubling in either direction
 * needed in MainWindow to adjust mouse coordinates from the emulator
 */
int MainDisplay::get_double_size()
{
    return double_size;
}

/**
 * Dump the current display to the file specified.
 *
 * @param filename Filename to save display image to
 * @param format Format to use when saving the image
 *
 * @return bool of success or failure
 */
bool MainDisplay::save_screenshot(QString filename, QString format)
{
    QByteArray ba;
    ba = format.toUtf8();
    
    const char *fmt = ba.constData();
    
    return this->image->save(filename, fmt);
}
