// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

#include "check-delegate.hpp"

#include <QAbstractItemView>
#include <QApplication>
#include <QPainter>

namespace {

// Palette colors, so the box follows the dark and light OBS themes.
QPixmap check_box(const QStyleOptionViewItem &option, const QSize &size, qreal ratio)
{
	QPixmap pixmap(size * ratio);
	pixmap.setDevicePixelRatio(ratio);
	pixmap.fill(Qt::transparent);

	const bool selected = option.state & QStyle::State_Selected;
	const QPalette &palette = option.palette;
	const qreal side = qMin(size.width(), size.height()) - 3;
	const QRectF box((size.width() - side) / 2, (size.height() - side) / 2, side, side);
	const auto at = [&box](qreal x, qreal y) {
		return QPointF(box.x() + x * box.width(), box.y() + y * box.height());
	};

	QPainter p(&pixmap);
	p.setRenderHint(QPainter::Antialiasing);
	const bool empty = option.checkState == Qt::Unchecked;
	p.setPen(QPen(palette.color(selected ? QPalette::HighlightedText : QPalette::Text), 1.2));
	p.setBrush(palette.brush(empty ? QPalette::Base : QPalette::Highlight));
	p.drawRoundedRect(box, 3, 3);
	if (empty)
		return pixmap;

	p.setPen(QPen(palette.color(QPalette::HighlightedText), 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
	if (option.checkState == Qt::PartiallyChecked)
		p.drawLine(at(0.25, 0.5), at(0.75, 0.5));
	else
		p.drawPolyline(QPolygonF({at(0.22, 0.52), at(0.42, 0.72), at(0.78, 0.3)}));
	return pixmap;
}

} // namespace

void CheckDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
	QStyleOptionViewItem item = option;
	initStyleOption(&item, index);
	const QWidget *widget = item.widget;
	QStyle *style = widget ? widget->style() : QApplication::style();

	if (item.features & QStyleOptionViewItem::HasCheckIndicator) {
		const QSize size = style->subElementRect(QStyle::SE_ItemViewItemCheckIndicator, &item, widget).size();
		const QPixmap box = check_box(item, size, painter->device()->devicePixelRatioF());
		// The same pixmap in every mode, or Qt tints it on a selected row.
		QIcon icon;
		for (const QIcon::Mode mode : {QIcon::Normal, QIcon::Disabled, QIcon::Active, QIcon::Selected})
			icon.addPixmap(box, mode);
		item.features &= ~QStyleOptionViewItem::HasCheckIndicator;
		item.features |= QStyleOptionViewItem::HasDecoration;
		item.icon = icon;
		item.decorationSize = size;
	}
	style->drawControl(QStyle::CE_ItemViewItem, &item, painter, widget);
}

void fix_item_check_boxes(QAbstractItemView *view)
{
#ifdef __APPLE__
	view->setItemDelegate(new CheckDelegate(view));
#else
	Q_UNUSED(view);
#endif
}
