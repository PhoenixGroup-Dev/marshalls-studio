#include "LowerThird.h"

#include <algorithm>
#include <obs-module.h>
#include <obs.h>
#include <graphics/graphics.h>

#include <QFontDatabase>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QTime>
#include <cmath>

namespace ms {

// --------------------------------------------------------------------------
// Rasterization
// --------------------------------------------------------------------------

QString LowerThirdRenderer::defaultFontFamily()
{
#if defined(_WIN32)
	return QStringLiteral("Segoe UI");
#elif defined(__APPLE__)
	return QStringLiteral("Helvetica Neue");
#else
	const QStringList families = QFontDatabase::families();
	for (const char *f : {"Inter", "Noto Sans", "DejaVu Sans", "Liberation Sans"})
		if (families.contains(QLatin1String(f)))
			return QLatin1String(f);
	return QFontDatabase::systemFont(QFontDatabase::GeneralFont).family();
#endif
}

namespace {

QFont makeFont(const QString &family, double px, int weight)
{
	QFont f(family.isEmpty() ? LowerThirdRenderer::defaultFontFamily() : family);
	f.setPixelSize(std::max(6, int(std::lround(px))));
	f.setWeight(QFont::Weight(weight));
	f.setHintingPreference(QFont::PreferNoHinting);
	f.setStyleStrategy(QFont::PreferAntialias);
	return f;
}

QString joinNonEmpty(const QStringList &parts, const QString &sep)
{
	QStringList kept;
	for (const auto &p : parts)
		if (!p.trimmed().isEmpty())
			kept.append(p.trimmed());
	return kept.join(sep);
}

QPoint placeOnCanvas(GraphicPosition pos, QSize box, QSize canvas)
{
	const int mx = int(canvas.width() * 0.055);  // title-safe margins
	const int mBottom = int(canvas.height() * 0.085);
	const int mTop = int(canvas.height() * 0.07);
	switch (pos) {
	case GraphicPosition::BottomLeft: return {mx, canvas.height() - mBottom - box.height()};
	case GraphicPosition::BottomCenter:
		return {(canvas.width() - box.width()) / 2, canvas.height() - mBottom - box.height()};
	case GraphicPosition::BottomRight:
		return {canvas.width() - mx - box.width(), canvas.height() - mBottom - box.height()};
	case GraphicPosition::TopLeft: return {mx, mTop};
	case GraphicPosition::TopRight: return {canvas.width() - mx - box.width(), mTop};
	case GraphicPosition::Center:
		return {(canvas.width() - box.width()) / 2, (canvas.height() - box.height()) / 2};
	}
	return {mx, canvas.height() - mBottom - box.height()};
}

} // namespace

namespace {

QImage newCanvas(double w, double h)
{
	QImage img(std::max(1, int(std::ceil(w))), std::max(1, int(std::ceil(h))), QImage::Format_RGBA8888_Premultiplied);
	img.fill(Qt::transparent);
	return img;
}

void setupPainter(QPainter &p)
{
	p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
}

// Text with a soft drop shadow (graphics without a plate must stay readable on
// any picture).
void shadowText(QPainter &p, const QRectF &r, int flags, const QString &t, const QColor &color, double size)
{
	const double o = std::max(1.0, size * 0.06);
	p.setPen(QColor(0, 0, 0, 110));
	p.drawText(r.translated(o * 1.6, o * 1.6), flags, t);
	p.setPen(QColor(0, 0, 0, 170));
	p.drawText(r.translated(o, o), flags, t);
	p.setPen(color);
	p.drawText(r, flags, t);
}

QColor readableOn(const QColor &bg)
{
	return bg.lightnessF() > 0.62 ? QColor(0x12, 0x14, 0x17) : QColor(0xFF, 0xFF, 0xFF);
}

// TV news: the name in an accent box, role/company in a plate box below.
QImage renderNews(const LowerThirdConfig &c, double H, const QString &line2, const QImage &logo)
{
	const QFont fName = makeFont(c.fontFamily, H * 0.046, 800), fRole = makeFont(c.fontFamily, H * 0.027, 500),
		    fSec = makeFont(c.fontFamily, H * 0.022, 400);
	const QFontMetricsF mn(fName), mr(fRole), ms(fSec);
	const double padX = H * 0.026, padY = H * 0.012, indent = H * 0.022;
	const QString sec = c.secondary.trimmed();
	const double h1 = mn.height() + padY * 2;
	const double h2 = line2.isEmpty() && sec.isEmpty()
				  ? 0.0
				  : padY * 2 + (line2.isEmpty() ? 0 : mr.height()) + (sec.isEmpty() ? 0 : ms.height()) +
					    (!line2.isEmpty() && !sec.isEmpty() ? H * 0.004 : 0);
	const double logoS = logo.isNull() ? 0.0 : h1 + h2;
	const double w1 = mn.horizontalAdvance(c.name) + padX * 2;
	const double w2 = std::max(mr.horizontalAdvance(line2), ms.horizontalAdvance(sec)) + padX * 2;
	const double w = logoS + std::max(w1, h2 > 0 ? indent + w2 : 0.0);
	QImage img = newCanvas(w, h1 + h2);
	QPainter p(&img);
	setupPainter(p);
	if (logoS > 0) {
		p.fillRect(QRectF(0, 0, logoS, h1 + h2), c.plate);
		const QImage l = logo.scaled(int(logoS * 0.8), int(logoS * 0.8), Qt::KeepAspectRatio, Qt::SmoothTransformation);
		p.drawImage(QPointF((logoS - l.width()) / 2, (h1 + h2 - l.height()) / 2), l);
	}
	p.fillRect(QRectF(logoS, 0, w1, h1), c.accent);
	p.setFont(fName);
	p.setPen(readableOn(c.accent));
	p.drawText(QRectF(logoS + padX, padY, w1 - padX * 2, mn.height()), Qt::AlignLeft | Qt::AlignVCenter, c.name);
	if (h2 > 0) {
		const double x2 = logoS + indent;
		p.fillRect(QRectF(x2, h1, w2, h2), c.plate);
		double y = h1 + padY;
		if (!line2.isEmpty()) {
			p.setFont(fRole);
			p.setPen(c.text);
			p.drawText(QRectF(x2 + padX, y, w2 - padX * 2, mr.height()), Qt::AlignLeft | Qt::AlignVCenter, line2);
			y += mr.height() + H * 0.004;
		}
		if (!sec.isEmpty()) {
			p.setFont(fSec);
			p.setPen(c.subText);
			p.drawText(QRectF(x2 + padX, y, w2 - padX * 2, ms.height()), Qt::AlignLeft | Qt::AlignVCenter, sec);
		}
	}
	return img;
}

// Small label above ("AO VIVO", "ENTREVISTA"…) + bar with name and role.
QImage renderTag(const LowerThirdConfig &c, double H, const QString &line2, const QImage &logo)
{
	const QFont fTag = makeFont(c.fontFamily, H * 0.022, 800), fName = makeFont(c.fontFamily, H * 0.040, 700),
		    fRole = makeFont(c.fontFamily, H * 0.028, 400);
	const QFontMetricsF mt(fTag), mn(fName), mr(fRole);
	const QString tag = c.secondary.trimmed().toUpper();
	const double padX = H * 0.024, padY = H * 0.013;
	const double tagH = tag.isEmpty() ? 0.0 : mt.height() + H * 0.012;
	const double tagW = tag.isEmpty() ? 0.0 : mt.horizontalAdvance(tag) + padX * 1.4;
	const double barH = mn.height() + padY * 2, stripe = std::max(2.0, H * 0.005);
	const double logoS = logo.isNull() ? 0.0 : barH;
	const QString sep = line2.isEmpty() ? QString() : QStringLiteral("   ");
	const double textW = mn.horizontalAdvance(c.name) + (line2.isEmpty() ? 0 : mr.horizontalAdvance(sep + line2));
	const double w = std::max(tagW, logoS + padX + textW + padX);
	QImage img = newCanvas(w, tagH + barH + stripe);
	QPainter p(&img);
	setupPainter(p);
	if (tagH > 0) {
		p.fillRect(QRectF(0, 0, tagW, tagH), c.accent);
		p.setFont(fTag);
		p.setPen(readableOn(c.accent));
		p.drawText(QRectF(0, 0, tagW, tagH), Qt::AlignCenter, tag);
	}
	p.fillRect(QRectF(0, tagH, w, barH), c.plate);
	p.fillRect(QRectF(0, tagH + barH, w, stripe), c.accent);
	if (logoS > 0) {
		const QImage l = logo.scaled(int(logoS * 0.72), int(logoS * 0.72), Qt::KeepAspectRatio, Qt::SmoothTransformation);
		p.drawImage(QPointF(padX * 0.6 + (logoS - l.width()) / 2, tagH + (barH - l.height()) / 2), l);
	}
	double x = logoS + padX;
	p.setFont(fName);
	p.setPen(c.text);
	p.drawText(QRectF(x, tagH, w - x, barH), Qt::AlignLeft | Qt::AlignVCenter, c.name);
	if (!line2.isEmpty()) {
		x += mn.horizontalAdvance(c.name);
		p.setFont(fRole);
		p.setPen(c.subText);
		p.drawText(QRectF(x, tagH, w - x, barH), Qt::AlignLeft | Qt::AlignVCenter, sep + line2);
	}
	return img;
}

// No plate: name with shadow, accent underline, role.
QImage renderModern(const LowerThirdConfig &c, double H, const QString &line2, const QImage &logo)
{
	const QFont fName = makeFont(c.fontFamily, H * 0.052, 800), fRole = makeFont(c.fontFamily, H * 0.029, 500);
	const QFontMetricsF mn(fName), mr(fRole);
	const QString sec = c.secondary.trimmed();
	const QString sub = joinNonEmpty({line2, sec}, QStringLiteral("  ·  "));
	const double rule = std::max(3.0, H * 0.007), gap = H * 0.010, sh = H * 0.006;
	const double logoS = logo.isNull() ? 0.0 : mn.height() + gap * 2 + rule + (sub.isEmpty() ? 0 : mr.height());
	const double textW = std::max(mn.horizontalAdvance(c.name), sub.isEmpty() ? 0.0 : mr.horizontalAdvance(sub));
	const double x0 = logoS > 0 ? logoS + H * 0.02 : 0.0;
	const double h = mn.height() + gap + rule + (sub.isEmpty() ? 0 : gap + mr.height()) + sh * 2;
	QImage img = newCanvas(x0 + textW + sh * 3, h);
	QPainter p(&img);
	setupPainter(p);
	if (logoS > 0) {
		const QImage l = logo.scaled(int(logoS), int(logoS), Qt::KeepAspectRatio, Qt::SmoothTransformation);
		p.drawImage(QPointF((logoS - l.width()) / 2, (h - l.height()) / 2), l);
	}
	double y = 0;
	p.setFont(fName);
	shadowText(p, QRectF(x0, y, textW + sh, mn.height()), Qt::AlignLeft | Qt::AlignVCenter, c.name, c.text, H * 0.05);
	y += mn.height() + gap;
	const double ruleW = std::max(mn.horizontalAdvance(c.name) * 0.45, H * 0.09);
	p.fillRect(QRectF(x0 + sh, y + sh, ruleW, rule), QColor(0, 0, 0, 120));
	p.fillRect(QRectF(x0, y, ruleW, rule), c.accent);
	y += rule + gap;
	if (!sub.isEmpty()) {
		p.setFont(fRole);
		shadowText(p, QRectF(x0, y, textW + sh, mr.height()), Qt::AlignLeft | Qt::AlignVCenter, sub, c.subText,
			   H * 0.03);
	}
	return img;
}

// Edge-to-edge strip: accent block (logo or label) + name and role.
QImage renderFullBand(const LowerThirdConfig &c, double H, QSize canvas, const QString &line2, const QImage &logo)
{
	const QFont fName = makeFont(c.fontFamily, H * 0.040, 800), fRole = makeFont(c.fontFamily, H * 0.026, 500),
		    fTag = makeFont(c.fontFamily, H * 0.026, 800);
	const QFontMetricsF mn(fName), mr(fRole), mt(fTag);
	const double w = canvas.width();
	const double h = std::max(H * 0.10, mn.height() + (line2.isEmpty() ? 0 : mr.height()) + H * 0.03);
	const double top = std::max(2.0, H * 0.005);
	const double safe = canvas.width() * 0.055; // text stays inside the title-safe area
	const QString tag = c.secondary.trimmed().toUpper();
	double blockW = safe * 0.6;
	if (!logo.isNull())
		blockW = std::max(blockW, safe + h * 0.9);
	else if (!tag.isEmpty())
		blockW = std::max(blockW, safe + mt.horizontalAdvance(tag) + H * 0.03);
	QImage img = newCanvas(w, h);
	QPainter p(&img);
	setupPainter(p);
	p.fillRect(QRectF(0, 0, w, h), c.plate);
	p.fillRect(QRectF(0, 0, blockW, h), c.accent);
	p.fillRect(QRectF(0, 0, w, top), c.accent);
	if (!logo.isNull()) {
		const QImage l = logo.scaled(int(h * 0.7), int(h * 0.7), Qt::KeepAspectRatio, Qt::SmoothTransformation);
		p.drawImage(QPointF(safe + (h * 0.9 - l.width()) / 2, (h - l.height()) / 2), l);
	} else if (!tag.isEmpty()) {
		p.setFont(fTag);
		p.setPen(readableOn(c.accent));
		p.drawText(QRectF(safe, 0, blockW - safe, h), Qt::AlignVCenter | Qt::AlignLeft, tag);
	}
	const double x = blockW + H * 0.03;
	const double textH = mn.height() + (line2.isEmpty() ? 0 : mr.height());
	double y = (h - textH) / 2 + top / 2;
	p.setFont(fName);
	p.setPen(c.text);
	p.drawText(QRectF(x, y, w - x - safe, mn.height()), Qt::AlignLeft | Qt::AlignVCenter,
		   mn.elidedText(c.name, Qt::ElideRight, w - x - safe));
	if (!line2.isEmpty()) {
		y += mn.height();
		p.setFont(fRole);
		p.setPen(c.subText);
		p.drawText(QRectF(x, y, w - x - safe, mr.height()), Qt::AlignLeft | Qt::AlignVCenter,
			   mr.elidedText(line2, Qt::ElideRight, w - x - safe));
	}
	return img;
}

// "URGENTE" label + large headline + optional line below.
QImage renderBreaking(const LowerThirdConfig &c, double H, QSize canvas, const QString &line2)
{
	const QFont fTag = makeFont(c.fontFamily, H * 0.030, 900), fHead = makeFont(c.fontFamily, H * 0.058, 800),
		    fSub = makeFont(c.fontFamily, H * 0.028, 500);
	const QFontMetricsF mt(fTag), mh(fHead), ms(fSub);
	const QString tag = c.secondary.trimmed().isEmpty() ? QStringLiteral("URGENTE") : c.secondary.trimmed().toUpper();
	const double w = canvas.width() * 0.89;
	const double padX = H * 0.03, padY = H * 0.014;
	const double tagH = mt.height() + padY * 1.4, tagW = mt.horizontalAdvance(tag) + padX * 1.6;
	const double headH = mh.height() + padY * 2 + (line2.isEmpty() ? 0 : ms.height() + H * 0.004);
	const double stripe = std::max(3.0, H * 0.007);
	QImage img = newCanvas(w, tagH + headH + stripe);
	QPainter p(&img);
	setupPainter(p);
	p.fillRect(QRectF(0, 0, tagW, tagH), c.accent);
	p.setFont(fTag);
	p.setPen(readableOn(c.accent));
	p.drawText(QRectF(0, 0, tagW, tagH), Qt::AlignCenter, tag);
	p.fillRect(QRectF(0, tagH, w, headH), c.plate);
	p.fillRect(QRectF(0, tagH + headH, w, stripe), c.accent);
	double y = tagH + padY;
	p.setFont(fHead);
	p.setPen(c.text);
	p.drawText(QRectF(padX, y, w - padX * 2, mh.height()), Qt::AlignLeft | Qt::AlignVCenter,
		   mh.elidedText(c.name, Qt::ElideRight, w - padX * 2));
	if (!line2.isEmpty()) {
		y += mh.height() + H * 0.004;
		p.setFont(fSub);
		p.setPen(c.subText);
		p.drawText(QRectF(padX, y, w - padX * 2, ms.height()), Qt::AlignLeft | Qt::AlignVCenter,
			   ms.elidedText(line2, Qt::ElideRight, w - padX * 2));
	}
	return img;
}

QStringList tickerItems(const LowerThirdConfig &c)
{
	QStringList items;
	for (const QString &l : c.tickerText.split(QLatin1Char('\n')))
		if (!l.trimmed().isEmpty())
			items << l.trimmed();
	if (items.isEmpty() && !c.name.trimmed().isEmpty())
		items << c.name.trimmed();
	return items;
}

// Bottom strip with a label and the scrolling text (separate layer).
void renderTicker(const LowerThirdConfig &c, double H, QSize canvas, const QImage &logo, RenderedGraphic &out)
{
	const QFont fLabel = makeFont(c.fontFamily, H * 0.026, 800), fText = makeFont(c.fontFamily, H * 0.030, 600);
	const QFontMetricsF ml(fLabel), mx(fText);
	const double w = canvas.width(), h = std::max(H * 0.062, mx.height() * 1.5);
	const double safe = canvas.width() * 0.035;
	const QString label = c.secondary.trimmed().toUpper();
	double labelW = 0;
	if (!label.isEmpty() || !logo.isNull())
		labelW = safe + (logo.isNull() ? 0 : h * 0.9) + (label.isEmpty() ? 0 : ml.horizontalAdvance(label)) + H * 0.03;
	QImage img = newCanvas(w, h);
	{
		QPainter p(&img);
		setupPainter(p);
		p.fillRect(QRectF(0, 0, w, h), c.plate);
		if (labelW > 0) {
			p.fillRect(QRectF(0, 0, labelW, h), c.accent);
			double x = safe;
			if (!logo.isNull()) {
				const QImage l = logo.scaled(int(h * 0.7), int(h * 0.7), Qt::KeepAspectRatio, Qt::SmoothTransformation);
				p.drawImage(QPointF(x + (h * 0.8 - l.width()) / 2, (h - l.height()) / 2), l);
				x += h * 0.9;
			}
			if (!label.isEmpty()) {
				p.setFont(fLabel);
				p.setPen(readableOn(c.accent));
				p.drawText(QRectF(x, 0, labelW - x, h), Qt::AlignVCenter | Qt::AlignLeft, label);
			}
		}
	}
	out.image = img;
	const QStringList items = tickerItems(c);
	if (items.isEmpty())
		return;
	// One period of the loop: every item followed by a separator.
	const QString sep = QStringLiteral("     \u2022     ");
	const QString period = items.join(sep) + sep;
	const double tw = std::max(1.0, mx.horizontalAdvance(period));
	QImage strip = newCanvas(tw, h);
	{
		QPainter p(&strip);
		setupPainter(p);
		p.setFont(fText);
		p.setPen(c.text);
		p.drawText(QRectF(0, 0, tw, h), Qt::AlignVCenter | Qt::AlignLeft, period);
	}
	out.scroll = strip;
	const int x0 = int(std::ceil(labelW + (labelW > 0 ? H * 0.02 : safe)));
	out.scrollArea = QRect(x0, 0, int(w) - x0, int(h));
	out.scrollSpeed = H * 0.15 * c.tickerSpeed;
}

// Corner bug: "AO VIVO" label + current time (+ logo).
QImage renderClock(const LowerThirdConfig &c, double H, const QImage &logo)
{
	const QFont fLabel = makeFont(c.fontFamily, H * 0.027, 800), fTime = makeFont(c.fontFamily, H * 0.030, 700);
	const QFontMetricsF ml(fLabel), mt(fTime);
	const QString label = c.name.trimmed().isEmpty() ? QStringLiteral("AO VIVO") : c.name.trimmed().toUpper();
	const QString time = LowerThirdRenderer::clockText(c);
	const double h = std::max(H * 0.052, mt.height() * 1.35), pad = H * 0.018, dot = h * 0.26;
	// Width of the time box from the widest digits, so it does not jitter.
	const QString widest = c.clockSeconds ? QStringLiteral("00:00:00") : QStringLiteral("00:00");
	const double timeW = mt.horizontalAdvance(widest) + pad * 2;
	const double labelW = dot + pad * 0.7 + ml.horizontalAdvance(label) + pad * 2;
	const double logoW = logo.isNull() ? 0.0 : h * 1.2;
	QImage img = newCanvas(logoW + labelW + timeW, h);
	QPainter p(&img);
	setupPainter(p);
	if (logoW > 0) {
		p.fillRect(QRectF(0, 0, logoW, h), c.plate);
		const QImage l = logo.scaled(int(h * 0.75), int(h * 0.75), Qt::KeepAspectRatio, Qt::SmoothTransformation);
		p.drawImage(QPointF((logoW - l.width()) / 2, (h - l.height()) / 2), l);
	}
	p.fillRect(QRectF(logoW, 0, labelW, h), c.accent);
	p.setPen(Qt::NoPen);
	p.setBrush(readableOn(c.accent));
	p.drawEllipse(QPointF(logoW + pad + dot / 2, h / 2), dot / 2, dot / 2);
	p.setFont(fLabel);
	p.setPen(readableOn(c.accent));
	p.drawText(QRectF(logoW + pad + dot + pad * 0.7, 0, labelW, h), Qt::AlignVCenter | Qt::AlignLeft, label);
	p.fillRect(QRectF(logoW + labelW, 0, timeW, h), c.plate);
	p.setFont(fTime);
	p.setPen(c.text);
	p.drawText(QRectF(logoW + labelW, 0, timeW, h), Qt::AlignCenter, time);
	return img;
}

QPoint placeEdgeToEdge(const LowerThirdConfig &c, QSize box, QSize canvas, double bottomMargin)
{
	const bool top = c.position == GraphicPosition::TopLeft || c.position == GraphicPosition::TopRight;
	if (top)
		return {0, int(canvas.height() * 0.035)};
	return {0, canvas.height() - int(canvas.height() * bottomMargin) - box.height()};
}

} // namespace

QString LowerThirdRenderer::clockText(const LowerThirdConfig &cfg)
{
	return QTime::currentTime().toString(cfg.clockSeconds ? QStringLiteral("HH:mm:ss") : QStringLiteral("HH:mm"));
}

RenderedGraphic LowerThirdRenderer::render(const LowerThirdConfig &c, QSize canvas)
{
	RenderedGraphic out;
	if (canvas.isEmpty())
		return out;
	// Sized from the short side, so a 9:16 canvas gets the same type size as 16:9.
	const double H = std::min(canvas.width(), canvas.height()) * c.scale;
	const QString line2 = joinNonEmpty({c.role, c.company}, QStringLiteral("  ·  "));
	QImage logo;
	if (!c.logoPath.isEmpty())
		logo.load(c.logoPath);

	switch (c.style) {
	case GraphicStyle::News:
		out.image = renderNews(c, H, line2, logo);
		break;
	case GraphicStyle::Tag:
		out.image = renderTag(c, H, line2, logo);
		break;
	case GraphicStyle::Modern:
		out.image = renderModern(c, H, line2, logo);
		break;
	case GraphicStyle::FullBand:
		out.image = renderFullBand(c, H, canvas, line2, logo);
		out.placement = QRect(placeEdgeToEdge(c, out.image.size(), canvas, 0.085), out.image.size());
		return out;
	case GraphicStyle::Breaking:
		out.image = renderBreaking(c, H, canvas, line2);
		out.placement = QRect(placeOnCanvas(c.position == GraphicPosition::TopLeft || c.position == GraphicPosition::TopRight
							    ? GraphicPosition::TopLeft
							    : GraphicPosition::BottomCenter,
						    out.image.size(), canvas),
				      out.image.size());
		return out;
	case GraphicStyle::Ticker:
		renderTicker(c, H, canvas, logo, out);
		out.placement = QRect(placeEdgeToEdge(c, out.image.size(), canvas, 0.025), out.image.size());
		return out;
	case GraphicStyle::Clock:
		out.image = renderClock(c, H, logo);
		break;
	default: break;
	}
	if (!out.image.isNull()) {
		out.placement = QRect(placeOnCanvas(c.position, out.image.size(), canvas), out.image.size());
		return out;
	}

	if (c.style == GraphicStyle::Title) {
		const QFont fTitle = makeFont(c.fontFamily, H * 0.075, 700);
		const QFont fSub = makeFont(c.fontFamily, H * 0.032, 500);
		const QFontMetricsF mt(fTitle), ms(fSub);
		const QString sub = joinNonEmpty({line2, c.secondary}, QStringLiteral("  ·  "));
		const double padX = H * 0.05, padY = H * 0.035;
		const double textW = std::max(mt.horizontalAdvance(c.name), sub.isEmpty() ? 0.0 : ms.horizontalAdvance(sub));
		const double w = std::min<double>(canvas.width() * 0.9, textW + padX * 2);
		const double rule = std::max(2.0, H * 0.006);
		const double h = padY * 2 + mt.height() + (sub.isEmpty() ? 0 : ms.height() + H * 0.012) + rule + H * 0.014;
		QImage img(int(std::ceil(w)), int(std::ceil(h)), QImage::Format_RGBA8888_Premultiplied);
		img.fill(Qt::transparent);
		QPainter p(&img);
		p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
		p.fillRect(QRectF(0, 0, w, h), c.plate);
		double y = padY;
		p.setFont(fTitle);
		p.setPen(c.text);
		p.drawText(QRectF(padX, y, w - 2 * padX, mt.height()), Qt::AlignHCenter | Qt::AlignVCenter,
			   mt.elidedText(c.name, Qt::ElideRight, w - 2 * padX));
		y += mt.height() + H * 0.014;
		const double ruleW = std::min(w * 0.18, H * 0.16);
		p.fillRect(QRectF((w - ruleW) / 2, y, ruleW, rule), c.accent);
		y += rule + H * 0.012;
		if (!sub.isEmpty()) {
			p.setFont(fSub);
			p.setPen(c.subText);
			p.drawText(QRectF(padX, y, w - 2 * padX, ms.height()), Qt::AlignHCenter | Qt::AlignVCenter,
				   ms.elidedText(sub, Qt::ElideRight, w - 2 * padX));
		}
		p.end();
		out.image = img;
	} else if (c.style == GraphicStyle::Band) {
		const double bandH = H * 0.085;
		const double w = canvas.width() * 0.89;
		const QFont fMain = makeFont(c.fontFamily, bandH * 0.42, 700);
		const QFont fTag = makeFont(c.fontFamily, bandH * 0.30, 800);
		const QFontMetricsF mm(fMain), mtag(fTag);
		const QString tag = c.secondary.trimmed().isEmpty() ? c.company.trimmed() : c.secondary.trimmed();
		const QString main = joinNonEmpty({c.name, c.role}, QStringLiteral(" — "));
		const double tagW = tag.isEmpty() ? bandH * 0.18 : mtag.horizontalAdvance(tag.toUpper()) + bandH * 0.7;
		QImage img(int(std::ceil(w)), int(std::ceil(bandH)), QImage::Format_RGBA8888_Premultiplied);
		img.fill(Qt::transparent);
		QPainter p(&img);
		p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
		p.fillRect(QRectF(0, 0, w, bandH), c.plate);
		p.fillRect(QRectF(0, 0, tagW, bandH), c.accent);
		if (!tag.isEmpty()) {
			p.setFont(fTag);
			p.setPen(QColor(255, 255, 255));
			p.drawText(QRectF(0, 0, tagW, bandH), Qt::AlignCenter, tag.toUpper());
		}
		double x = tagW + bandH * 0.4;
		if (!logo.isNull()) {
			const double lh = bandH * 0.62;
			const QImage l = logo.scaledToHeight(int(lh), Qt::SmoothTransformation);
			p.drawImage(QPointF(w - l.width() - bandH * 0.3, (bandH - l.height()) / 2), l);
		}
		p.setFont(fMain);
		p.setPen(c.text);
		p.drawText(QRectF(x, 0, w - x - bandH * 0.4, bandH), Qt::AlignVCenter | Qt::AlignLeft,
			   mm.elidedText(main, Qt::ElideRight, w - x - bandH * 0.4));
		p.end();
		out.image = img;
	} else { // LowerThird
		const QFont fName = makeFont(c.fontFamily, H * 0.044, 700);
		const QFont fRole = makeFont(c.fontFamily, H * 0.026, 500);
		const QFont fSec = makeFont(c.fontFamily, H * 0.021, 400);
		const QFontMetricsF mn(fName), mr(fRole), msec(fSec);
		const double padX = H * 0.028, padY = H * 0.016, gap = H * 0.004;
		const double accentW = std::max(3.0, H * 0.008);
		double textH = mn.height();
		if (!line2.isEmpty())
			textH += gap + mr.height();
		if (!c.secondary.trimmed().isEmpty())
			textH += gap + msec.height();
		const double h = textH + padY * 2;
		const double logoSize = logo.isNull() ? 0.0 : h - padY * 1.2;
		double textW = mn.horizontalAdvance(c.name);
		textW = std::max(textW, mr.horizontalAdvance(line2));
		textW = std::max(textW, msec.horizontalAdvance(c.secondary));
		double w = accentW + padX + (logoSize > 0 ? logoSize + padX * 0.8 : 0) + textW + padX * 1.4;
		w = std::clamp(w, canvas.width() * 0.2, canvas.width() * 0.89);
		QImage img(int(std::ceil(w)), int(std::ceil(h)), QImage::Format_RGBA8888_Premultiplied);
		img.fill(Qt::transparent);
		QPainter p(&img);
		p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
		p.fillRect(QRectF(0, 0, w, h), c.plate);
		p.fillRect(QRectF(0, 0, accentW, h), c.accent);
		double x = accentW + padX;
		if (logoSize > 0) {
			const QImage l = logo.scaled(int(logoSize), int(logoSize), Qt::KeepAspectRatio, Qt::SmoothTransformation);
			p.drawImage(QPointF(x + (logoSize - l.width()) / 2, (h - l.height()) / 2), l);
			x += logoSize + padX * 0.8;
		}
		const double avail = w - x - padX;
		double y = padY;
		p.setFont(fName);
		p.setPen(c.text);
		p.drawText(QRectF(x, y, avail, mn.height()), Qt::AlignLeft | Qt::AlignVCenter,
			   mn.elidedText(c.name, Qt::ElideRight, avail));
		y += mn.height() + gap;
		if (!line2.isEmpty()) {
			p.setFont(fRole);
			p.setPen(c.subText);
			p.drawText(QRectF(x, y, avail, mr.height()), Qt::AlignLeft | Qt::AlignVCenter,
				   mr.elidedText(line2, Qt::ElideRight, avail));
			y += mr.height() + gap;
		}
		if (!c.secondary.trimmed().isEmpty()) {
			p.setFont(fSec);
			p.setPen(c.subText);
			p.drawText(QRectF(x, y, avail, msec.height()), Qt::AlignLeft | Qt::AlignVCenter,
				   msec.elidedText(c.secondary, Qt::ElideRight, avail));
		}
		p.end();
		out.image = img;
	}
	out.placement = QRect(placeOnCanvas(c.style == GraphicStyle::Band && c.position != GraphicPosition::TopLeft &&
							    c.position != GraphicPosition::TopRight
						    ? GraphicPosition::BottomCenter
						    : c.position,
					    out.image.size(), canvas),
			      out.image.size());
	return out;
}

// --------------------------------------------------------------------------
// Controller (shared state)
// --------------------------------------------------------------------------

void GraphicController::setGraphic(const RenderedGraphic &g, GraphicAnimation in, GraphicAnimation out, int animMs,
				   double holdSeconds)
{
	std::lock_guard<std::mutex> l(m_mutex);
	m_pending = g;
	m_pending.image = g.image.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
	if (!g.scroll.isNull())
		m_pending.scroll = g.scroll.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
	m_hasPending = true;
	m_in = in;
	m_out = out;
	m_animSec = std::max(0, animMs) / 1000.0f;
	m_holdSec = float(holdSeconds);
}

void GraphicController::show()
{
	m_request.store(1);
}

void GraphicController::hide()
{
	m_request.store(2);
}

static float easeOutCubic(float t)
{
	const float u = 1.0f - t;
	return 1.0f - u * u * u;
}

void GraphicController::tick(float seconds)
{
	const int req = m_request.exchange(0);
	GraphicPhase ph = GraphicPhase(m_phase.load());
	float animSec, holdSec;
	GraphicAnimation in, out;
	{
		std::lock_guard<std::mutex> l(m_mutex);
		animSec = m_animSec;
		holdSec = m_holdSec;
		in = m_in;
		out = m_out;
	}
	if (req == 1 && (ph == GraphicPhase::Hidden || ph == GraphicPhase::Out)) {
		// Reverse an ongoing exit from where it is.
		m_progress = (ph == GraphicPhase::Out) ? 1.0f - m_progress : 0.0f;
		ph = GraphicPhase::In;
		m_held = 0.0f;
		if (in == GraphicAnimation::Cut || animSec <= 0.0f)
			m_progress = 1.0f;
	} else if (req == 1 && ph == GraphicPhase::Hold) {
		m_held = 0.0f; // re-trigger restarts the hold timer
	} else if (req == 2 && (ph == GraphicPhase::In || ph == GraphicPhase::Hold)) {
		m_progress = (ph == GraphicPhase::In) ? 1.0f - m_progress : 0.0f;
		ph = GraphicPhase::Out;
		if (out == GraphicAnimation::Cut || animSec <= 0.0f)
			m_progress = 1.0f;
	}

	const float step = animSec > 0.0f ? seconds / animSec : 1.0f;
	switch (ph) {
	case GraphicPhase::In:
		m_progress = std::min(1.0f, m_progress + step);
		if (m_progress >= 1.0f) {
			ph = GraphicPhase::Hold;
			m_held = 0.0f;
		}
		break;
	case GraphicPhase::Hold:
		m_held += seconds;
		if (holdSec > 0.0f && m_held >= holdSec) {
			ph = GraphicPhase::Out;
			m_progress = (out == GraphicAnimation::Cut) ? 1.0f : 0.0f;
		}
		break;
	case GraphicPhase::Out:
		m_progress = std::min(1.0f, m_progress + step);
		if (m_progress >= 1.0f) {
			ph = GraphicPhase::Hidden;
			m_progress = 0.0f;
		}
		break;
	case GraphicPhase::Hidden: break;
	}
	m_phase.store(int(ph));
	// The ticker keeps running while the graphic is on screen.
	if (ph != GraphicPhase::Hidden && m_scrollW > 0 && m_scrollSpeed > 0.0f)
		m_scrollOffset = std::fmod(m_scrollOffset + m_scrollSpeed * seconds, float(m_scrollW));
}

static const char *kEffect = R"(
uniform float4x4 ViewProj;
uniform texture2d image;
uniform float opacity;

sampler_state def_sampler {
	Filter   = Linear;
	AddressU = Clamp;
	AddressV = Clamp;
};

struct VertInOut {
	float4 pos : POSITION;
	float2 uv  : TEXCOORD0;
};

VertInOut VSDefault(VertInOut vert_in)
{
	VertInOut vert_out;
	vert_out.pos = mul(float4(vert_in.pos.xyz, 1.0), ViewProj);
	vert_out.uv  = vert_in.uv;
	return vert_out;
}

float4 PSDraw(VertInOut vert_in) : TARGET
{
	return image.Sample(def_sampler, vert_in.uv) * opacity;
}

technique Draw
{
	pass
	{
		vertex_shader = VSDefault(vert_in);
		pixel_shader  = PSDraw(vert_in);
	}
}
)";

void GraphicController::render()
{
	{
		std::lock_guard<std::mutex> l(m_mutex);
		if (m_hasPending) {
			m_hasPending = false;
			if (m_texture) {
				gs_texture_destroy(static_cast<gs_texture_t *>(m_texture));
				m_texture = nullptr;
			}
			if (!m_pending.image.isNull()) {
				const uint8_t *data = m_pending.image.constBits();
				m_texture = gs_texture_create(uint32_t(m_pending.image.width()),
							      uint32_t(m_pending.image.height()), GS_RGBA, 1, &data, 0);
			}
			m_place = m_pending.placement;
			if (m_scrollTex) {
				gs_texture_destroy(static_cast<gs_texture_t *>(m_scrollTex));
				m_scrollTex = nullptr;
			}
			m_scrollW = m_scrollH = 0;
			if (!m_pending.scroll.isNull() && !m_pending.scrollArea.isEmpty()) {
				const uint8_t *data = m_pending.scroll.constBits();
				m_scrollTex = gs_texture_create(uint32_t(m_pending.scroll.width()),
								uint32_t(m_pending.scroll.height()), GS_RGBA, 1, &data, 0);
				m_scrollW = m_pending.scroll.width();
				m_scrollH = m_pending.scroll.height();
				m_scrollOffset = std::fmod(m_scrollOffset, float(m_scrollW));
			}
			m_scrollArea = m_pending.scrollArea;
			m_scrollSpeed = float(m_pending.scrollSpeed);
			m_pending = {};
		}
	}
	if (!m_effect) {
		char *errors = nullptr;
		m_effect = gs_effect_create(kEffect, "marshalls_graphic.effect", &errors);
		if (errors) {
			blog(LOG_ERROR, "[marshalls] graphic effect: %s", errors);
			bfree(errors);
		}
	}
	const GraphicPhase ph = GraphicPhase(m_phase.load());
	if (ph == GraphicPhase::Hidden || !m_texture || !m_effect)
		return;

	GraphicAnimation anim;
	{
		std::lock_guard<std::mutex> l(m_mutex);
		anim = (ph == GraphicPhase::Out) ? m_out : m_in;
	}
	float vis = 1.0f; // 0 = invisible, 1 = fully in
	if (ph == GraphicPhase::In)
		vis = easeOutCubic(m_progress);
	else if (ph == GraphicPhase::Out)
		vis = 1.0f - easeOutCubic(m_progress);

	float opacity = 1.0f, dx = 0.0f;
	uint32_t revealW = uint32_t(m_place.width());
	switch (anim) {
	case GraphicAnimation::Slide:
		opacity = vis;
		dx = -(1.0f - vis) * float(m_place.height()) * 0.9f;
		break;
	case GraphicAnimation::Wipe:
		revealW = uint32_t(std::max(1.0f, std::round(vis * float(m_place.width()))));
		break;
	case GraphicAnimation::Fade: opacity = vis; break;
	case GraphicAnimation::Cut: break;
	}
	if (opacity <= 0.001f)
		return;

	gs_effect_t *effect = static_cast<gs_effect_t *>(m_effect);
	gs_texture_t *tex = static_cast<gs_texture_t *>(m_texture);
	gs_effect_set_texture(gs_effect_get_param_by_name(effect, "image"), tex);
	gs_effect_set_float(gs_effect_get_param_by_name(effect, "opacity"), opacity);

	const bool prevSrgb = gs_framebuffer_srgb_enabled();
	gs_enable_framebuffer_srgb(false);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	gs_matrix_push();
	gs_matrix_translate3f(float(m_place.x()) + dx, float(m_place.y()), 0.0f);
	while (gs_effect_loop(effect, "Draw"))
		gs_draw_sprite_subregion(tex, 0, 0, 0, revealW, uint32_t(m_place.height()));
	if (m_scrollTex && m_scrollW > 0) {
		// Copies of the text loop side by side, clipped to the scroll area and
		// to the part already revealed by a wipe.
		gs_texture_t *st = static_cast<gs_texture_t *>(m_scrollTex);
		gs_effect_set_texture(gs_effect_get_param_by_name(effect, "image"), st);
		const int left = m_scrollArea.left();
		const int right = std::min(m_scrollArea.left() + m_scrollArea.width(), int(revealW));
		const int top = m_scrollArea.top() + (m_scrollArea.height() - m_scrollH) / 2;
		double x = double(left) - double(m_scrollOffset);
		while (x < right) {
			const int x0 = std::max(left, int(std::floor(x)));
			const int x1 = std::min(right, int(std::floor(x)) + m_scrollW);
			if (x1 > x0) {
				const uint32_t sx = uint32_t(x0 - int(std::floor(x)));
				gs_matrix_push();
				gs_matrix_translate3f(float(x0), float(top), 0.0f);
				while (gs_effect_loop(effect, "Draw"))
					gs_draw_sprite_subregion(st, 0, sx, 0, uint32_t(x1 - x0), uint32_t(m_scrollH));
				gs_matrix_pop();
			}
			x += m_scrollW;
		}
	}
	gs_matrix_pop();
	gs_blend_state_pop();
	gs_enable_framebuffer_srgb(prevSrgb);
}

void GraphicController::destroyGraphics()
{
	obs_enter_graphics();
	if (m_texture)
		gs_texture_destroy(static_cast<gs_texture_t *>(m_texture));
	if (m_scrollTex)
		gs_texture_destroy(static_cast<gs_texture_t *>(m_scrollTex));
	if (m_effect)
		gs_effect_destroy(static_cast<gs_effect_t *>(m_effect));
	obs_leave_graphics();
	m_scrollTex = nullptr;
	m_scrollW = m_scrollH = 0;
	m_texture = nullptr;
	m_effect = nullptr;
}

// --------------------------------------------------------------------------
// libobs source type
// --------------------------------------------------------------------------

namespace {

struct GraphicSourceData {
	GraphicController *controller = nullptr;
};

const char *gsGetName(void *)
{
	return "Marshalls Graphic";
}

void *gsCreate(obs_data_t *settings, obs_source_t *)
{
	auto *d = new GraphicSourceData;
	d->controller = static_cast<GraphicController *>(
		reinterpret_cast<void *>(uintptr_t(obs_data_get_int(settings, "controller"))));
	return d;
}

void gsDestroy(void *data)
{
	auto *d = static_cast<GraphicSourceData *>(data);
	if (d->controller)
		d->controller->destroyGraphics();
	delete d;
}

uint32_t gsWidth(void *)
{
	obs_video_info ovi;
	return obs_get_video_info(&ovi) ? ovi.base_width : 0;
}

uint32_t gsHeight(void *)
{
	obs_video_info ovi;
	return obs_get_video_info(&ovi) ? ovi.base_height : 0;
}

void gsTick(void *data, float seconds)
{
	auto *d = static_cast<GraphicSourceData *>(data);
	if (d->controller)
		d->controller->tick(seconds);
}

void gsRender(void *data, gs_effect_t *)
{
	auto *d = static_cast<GraphicSourceData *>(data);
	if (d->controller)
		d->controller->render();
}

} // namespace

void registerGraphicSource()
{
	// Called after every obs_startup(): the type registry is reset on shutdown.
	obs_source_info info = {};
	info.id = kGraphicSourceId;
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_CAP_DISABLED;
	info.get_name = gsGetName;
	info.create = gsCreate;
	info.destroy = gsDestroy;
	info.get_width = gsWidth;
	info.get_height = gsHeight;
	info.video_tick = gsTick;
	info.video_render = gsRender;
	obs_register_source(&info);
}

obs_source_t *createGraphicSource(const QString &name, GraphicController *controller)
{
	obs_data_t *s = obs_data_create();
	obs_data_set_int(s, "controller", static_cast<long long>(reinterpret_cast<uintptr_t>(controller)));
	obs_source_t *src = obs_source_create_private(kGraphicSourceId, name.toUtf8().constData(), s);
	obs_data_release(s);
	return src;
}

} // namespace ms
