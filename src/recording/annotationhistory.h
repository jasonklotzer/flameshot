// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#pragma once

#include <QList>

// Undo history made of snapshots of the visible annotations. T should be cheap
// to copy, such as a shared pointer.
template<typename T>
class AnnotationHistory
{
public:
    explicit AnnotationHistory(const QList<T>& initial = {})
      : m_snapshots({ initial })
    {}

    const QList<T>& items() const { return m_snapshots.at(m_current); }
    bool canUndo() const { return m_current > 0; }
    bool canRedo() const { return m_current + 1 < m_snapshots.size(); }

    void add(const T& item) { push(items() + QList<T>{ item }); }
    void clear()
    {
        if (!items().isEmpty()) {
            push({});
        }
    }
    void undo()
    {
        if (canUndo()) {
            --m_current;
        }
    }
    void redo()
    {
        if (canRedo()) {
            ++m_current;
        }
    }
    // Go back to the annotations the recording was started with
    void reset() { *this = AnnotationHistory(m_snapshots.first()); }

private:
    void push(const QList<T>& items)
    {
        m_snapshots.resize(m_current + 1);
        m_snapshots.append(items);
        ++m_current;
    }

    QList<QList<T>> m_snapshots;
    int m_current = 0;
};
