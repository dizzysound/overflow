// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

#pragma once

#include <QStyledItemDelegate>

class QAbstractItemView;

// The macOS style in Qt 6.11 (the Qt that OBS 33 ships) paints a list or tree
// item's check box in the top-left corner of the view instead of in the item's
// row, which leaves the rows with no visible box. This delegate paints the box
// itself, as the item's icon, so the style never draws it. Clicking and
// keyboard toggling stay Qt's own.
class CheckDelegate final : public QStyledItemDelegate {
public:
	using QStyledItemDelegate::QStyledItemDelegate;
	void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
};

// Uses CheckDelegate for the view on macOS; does nothing elsewhere. Only for
// items that have no icon of their own next to the check box.
void fix_item_check_boxes(QAbstractItemView *view);
