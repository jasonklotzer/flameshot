// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#pragma once

#include "recording/annotationhistory.h"
#include "tools/capturecontext.h"
#include "tools/capturetool.h"

#include <QPointer>
#include <QSharedPointer>
#include <QWidget>

using Annotation = QSharedPointer<CaptureTool>;

// Transparent window on top of the recorded region. It shows the annotations,
// which are recorded with the rest of the screen. Clicks go through to the
// windows below unless a drawing tool is active.
class RecordingOverlay : public QWidget
{
    Q_OBJECT
public:
    // The origin is the position of the region on its screen. Annotations use
    // coordinates of the screen, like they do in the capture widget.
    RecordingOverlay(const QRect& geometry,
                     const QPoint& origin,
                     const QList<Annotation>& annotations,
                     const QList<QRect>& covers,
                     const QColor& color);
    ~RecordingOverlay() override;

    static const QList<CaptureTool::Type>& toolTypes();

    CaptureTool::Type activeType() const;
    QColor color() const { return m_context.color; }
    bool canUndo() const { return m_history.canUndo(); }
    bool canRedo() const { return m_history.canRedo(); }

public slots:
    // Activate the tool, or deactivate it if it already is active
    void toggleTool(CaptureTool::Type type);
    void deactivateTool();
    void setColor(const QColor& color);
    void changeSize(int delta);
    void undo();
    void redo();
    void clear();
    // Back to the annotations that were there from the start
    void reset();

signals:
    void stateChanged();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    void initShortcuts();
    void handleRequest(CaptureTool::Request request);
    void setInputEnabled(bool enabled);
    void takeKeyboard();
    void giveKeyboardBack();
    void finishDrawing();
    void annotationsChanged();

    QPoint m_origin;
    QList<QRect> m_covers;
    AnnotationHistory<Annotation> m_history;
    CaptureContext m_context;
    CaptureTool* m_tool = nullptr; // prototype of the active tool
    Annotation m_drawing;          // annotation that is being drawn
    QPointer<QWidget> m_editor;    // text editor of the drawn annotation
    quint32 m_previousFocus = 0;   // X11 window that had the keyboard before
};
