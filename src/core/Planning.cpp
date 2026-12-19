#include "Planning.h"

#include <algorithm>
#include <QUrl>
#include <cmath>

namespace ms {

double estimateVideoKbps(const EncoderSettings &enc, int width, int height, double fps)
{
	if (enc.rateControl == RateControl::CBR || enc.rateControl == RateControl::VBR)
		return enc.videoBitrateKbps;
	// CRF: ~0.1 bpp at crf 20 for talking-head content, doubling every 6 steps.
	const double bpp = 0.1 * std::pow(2.0, (20.0 - enc.crf) / 6.0);
	return width * height * fps * bpp / 1000.0;
}

DiskEstimate estimateDisk(const RecordingSettings &rec, int width, int height, double fps, int audioTracks,
			  qint64 freeBytes)
{
	DiskEstimate e;
	const double kbps = estimateVideoKbps(rec.encoder, width, height, fps) +
			    rec.encoder.audioBitrateKbps * std::max(1, audioTracks);
	e.mbPerMinute = kbps * 60.0 / 8.0 / 1024.0;
	const double usableMb = double(freeBytes) / (1024.0 * 1024.0) - rec.minFreeMb;
	e.belowMinimum = usableMb <= 0.0;
	e.minutesRemaining = e.mbPerMinute > 0 ? std::max(0.0, usableMb / e.mbPerMinute) : 0.0;
	e.warn = e.belowMinimum || e.minutesRemaining < 30.0;
	return e;
}

const QVector<PlatformPreset> &platformPresets()
{
	static const QVector<PlatformPreset> presets = {
		{"youtube", "YouTube", {"rtmps://a.rtmps.youtube.com:443/live2", "rtmp://a.rtmp.youtube.com/live2"}, 51000,
		 false, 2},
		{"twitch", "Twitch", {"rtmp://live.twitch.tv/app"}, 6000, false, 2},
		{"facebook", "Facebook Live", {"rtmps://live-api-s.facebook.com:443/rtmp/"}, 8000, true, 2},
		// Instagram shows the server and a new key per live in its Live Producer.
		{"instagram", "Instagram Live", {"rtmps://live-upload.instagram.com:443/rtmp/"}, 6000, true, 2},
		{"custom", QStringLiteral("Servidor personalizado (RTMP/RTMPS)"), {}, 0, false, 2},
	};
	return presets;
}

const PlatformPreset *findPlatform(const QString &id)
{
	for (const auto &p : platformPresets())
		if (p.id == id)
			return &p;
	return nullptr;
}

QVector<ValidationIssue> validateDestination(const StreamSettings &s, const StreamDestination &d, const QString &key,
					     const VideoSettings &video)
{
	using S = ValidationIssue::Severity;
	QVector<ValidationIssue> out;
	const QUrl url(d.server.trimmed());
	const QString scheme = url.scheme().toLower();
	if (d.server.trimmed().isEmpty())
		out.append({S::Error, QStringLiteral("Informe a URL do servidor.")});
	else if (scheme != "rtmp" && scheme != "rtmps")
		out.append({S::Error, QStringLiteral("Protocolo não suportado: use rtmp:// ou rtmps://.")});
	else if (url.host().isEmpty())
		out.append({S::Error, QStringLiteral("URL do servidor sem host.")});

	if (key.trimmed().isEmpty())
		out.append({S::Error, QStringLiteral("Informe a chave de transmissão.")});
	else if (d.server.contains(key))
		out.append({S::Warning, QStringLiteral("A chave parece estar também na URL do servidor.")});

	const PlatformPreset *p = findPlatform(d.platform);
	if (p) {
		if (p->requiresRtmps && scheme == "rtmp")
			out.append({S::Error, QStringLiteral("%1 exige RTMPS.").arg(p->label)});
		if (p->maxVideoKbps > 0 && s.encoder.videoBitrateKbps > p->maxVideoKbps)
			out.append({S::Warning, QStringLiteral("Bitrate de vídeo acima do máximo recomendado por %1 (%2 kbps).")
						      .arg(p->label)
						      .arg(p->maxVideoKbps)});
		if (s.encoder.keyframeSec == 0 || s.encoder.keyframeSec > p->keyframeSec)
			out.append({S::Warning, QStringLiteral("Intervalo de keyframe recomendado: %1 s.").arg(p->keyframeSec)});
	}
	if (d.platform == QLatin1String("instagram")) {
		out.append({S::Warning, QStringLiteral("Instagram gera uma chave nova a cada live: atualize-a antes de transmitir.")});
		if (video.outputWidth > video.outputHeight)
			out.append({S::Warning, QStringLiteral("Instagram é vertical: a imagem horizontal aparecerá com faixas ou cortada.")});
	}
	return out;
}

int requiredUploadKbps(const StreamSettings &s)
{
	return int(s.enabledDestinations().size()) * (s.encoder.videoBitrateKbps + s.encoder.audioBitrateKbps);
}

QVector<ValidationIssue> validateStream(const StreamSettings &s, const QMap<QString, QString> &keys,
					const VideoSettings &video)
{
	using S = ValidationIssue::Severity;
	QVector<ValidationIssue> out;
	const auto enabled = s.enabledDestinations();
	if (enabled.isEmpty()) {
		out.append({S::Error, QStringLiteral("Nenhum destino de transmissão ativo.")});
		return out;
	}
	QStringList targets;
	for (const auto &d : enabled) {
		const QString label = d.name.isEmpty() ? d.platform : d.name;
		for (const auto &i : validateDestination(s, d, keys.value(d.uid), video))
			out.append({i.severity, QStringLiteral("%1: %2").arg(label, i.message)});
		const QString target = d.server.trimmed() + QLatin1Char('|') + keys.value(d.uid).trimmed();
		if (!keys.value(d.uid).trimmed().isEmpty() && targets.contains(target))
			out.append({S::Error, QStringLiteral("%1: mesmo servidor e chave de outro destino.").arg(label)});
		targets.append(target);
	}
	if (s.encoder.rateControl == RateControl::CRF)
		out.append({S::Warning, QStringLiteral("CRF não é adequado para transmissão; será usado CBR.")});
	const double pixelsPerSec = double(video.outputWidth) * video.outputHeight * video.fpsNum / video.fpsDen;
	const double bpp = s.encoder.videoBitrateKbps * 1000.0 / std::max(1.0, pixelsPerSec);
	if (bpp < 0.03)
		out.append({S::Warning, QStringLiteral("Bitrate baixo para %1x%2: a imagem pode ficar pixelada.")
					      .arg(video.outputWidth)
					      .arg(video.outputHeight)});
	if (enabled.size() > 1)
		out.append({S::Warning, QStringLiteral("%1 destinos: a internet precisa de ~%2 Mb/s de upload estável "
						       "(o vídeo é codificado uma vez só; o envio é multiplicado).")
					      .arg(enabled.size())
					      .arg(requiredUploadKbps(s) * 1.3 / 1000.0, 0, 'f', 1)});
	if (s.delaySec > 0 && s.delaySec * requiredUploadKbps(s) / 8 > 512 * 1024)
		out.append({S::Warning, QStringLiteral("Atraso longo com bitrate alto consome muita memória.")});
	return out;
}

const QVector<LayoutPreset> &layoutPresets()
{
	using O = LayoutPreset::Orientation;
	static const QVector<LayoutPreset> presets = {
		{"full", QStringLiteral("Tela cheia"), 1, O::Any},
		{"side_by_side", QStringLiteral("Lado a lado"), 2, O::Landscape},
		{"three_up", QStringLiteral("Três lado a lado"), 3, O::Landscape},
		{"grid_2x2", QStringLiteral("Grade 2×2"), 4, O::Any},
		{"host_guest", QStringLiteral("Apresentador + convidado (destaque)"), 2, O::Landscape},
		{"pip_br", QStringLiteral("Tela + câmera (canto inferior direito)"), 2, O::Landscape},
		{"pip_bl", QStringLiteral("Tela + câmera (canto inferior esquerdo)"), 2, O::Landscape},
		{"screen_side", QStringLiteral("Apresentação + câmera lateral"), 2, O::Landscape},
		{"feature_two", QStringLiteral("Destaque + duas câmeras"), 3, O::Landscape},
		// With a background: layer 1 is the background (image/video), cameras on top.
		{"bg_two", QStringLiteral("Fundo + duas câmeras lado a lado"), 3, O::Landscape},
		{"bg_three", QStringLiteral("Fundo + três câmeras"), 4, O::Landscape},
		{"bg_pip", QStringLiteral("Fundo + tela + câmera no canto"), 3, O::Landscape},
		// Vertical (9:16) productions.
		{"stack_two", QStringLiteral("Duas câmeras empilhadas"), 2, O::Portrait},
		{"stack_three", QStringLiteral("Três câmeras empilhadas"), 3, O::Portrait},
		{"bg_stack_two", QStringLiteral("Fundo + duas câmeras empilhadas"), 3, O::Portrait},
		// TV framing: framed windows over a background, room left for lower thirds.
		{"tv_interview", QStringLiteral("Entrevista (fundo + 2 câmeras)"), 3, O::Landscape, true},
		{"tv_anchor_screen", QStringLiteral("Apresentador + telão (fundo + tela + câmera)"), 3, O::Landscape, true},
		{"tv_debate3", QStringLiteral("Debate (fundo + 3 câmeras)"), 4, O::Landscape, true},
		{"tv_call4", QStringLiteral("Videochamada 2×2 (fundo + 4)"), 5, O::Landscape, true},
		{"tv_pip_frame", QStringLiteral("Tela + câmera com moldura"), 2, O::Landscape, true},
		{"tv_v_interview", QStringLiteral("Entrevista (fundo + 2 câmeras)"), 3, O::Portrait, true},
		{"tv_v_anchor_screen", QStringLiteral("Apresentador + telão (fundo + tela + câmera)"), 3, O::Portrait, true},
		{"tv_v_debate3", QStringLiteral("Debate (fundo + 3 câmeras)"), 4, O::Portrait, true},
		{"tv_v_call4", QStringLiteral("Videochamada 2×2 (fundo + 4)"), 5, O::Portrait, true},
		{"tv_v_pip", QStringLiteral("Câmera + tela com moldura"), 2, O::Portrait, true},
	};
	return presets;
}

bool layoutUsesFill(const QString &presetId)
{
	return presetId == "side_by_side" || presetId == "three_up" || presetId == "host_guest" ||
	       presetId == "feature_two" || presetId == "screen_side" || presetId.startsWith("bg_") ||
	       presetId.startsWith("stack_") || presetId.startsWith("tv_");
}

int layoutBorder(const QString &presetId, int index)
{
	// Layer 0 is the background (or the full-screen picture under a PiP).
	return presetId.startsWith("tv_") && index >= 1 ? 6 : 0;
}

QVector<QRectF> layoutRects(const QString &id, int count)
{
	QVector<QRectF> r;
	if (count <= 0)
		return r;
	const double m = 0.0; // edge-to-edge; spacing is a design choice of the scene
	if (id == "side_by_side") {
		for (int i = 0; i < count; ++i)
			r.append(i < 2 ? QRectF(i * 0.5, 0, 0.5, 1) : QRectF(0, 0, 1, 1));
	} else if (id == "three_up") {
		for (int i = 0; i < count; ++i)
			r.append(i < 3 ? QRectF(i / 3.0, 0, 1 / 3.0, 1) : QRectF(0, 0, 1, 1));
	} else if (id == "grid_2x2") {
		for (int i = 0; i < count; ++i)
			r.append(i < 4 ? QRectF((i % 2) * 0.5, (i / 2) * 0.5, 0.5, 0.5) : QRectF(0, 0, 1, 1));
	} else if (id == "host_guest") {
		for (int i = 0; i < count; ++i)
			r.append(i == 0 ? QRectF(0, 0, 0.62, 1) : i == 1 ? QRectF(0.62, 0, 0.38, 1) : QRectF(0, 0, 1, 1));
	} else if (id == "pip_br" || id == "pip_bl") {
		const double w = 0.28, h = 0.28, pad = 0.025;
		for (int i = 0; i < count; ++i) {
			if (i == 0)
				r.append(QRectF(0, 0, 1, 1));
			else
				r.append(QRectF(id == "pip_br" ? 1 - w - pad : pad, 1 - h - pad, w, h));
		}
	} else if (id == "screen_side") {
		for (int i = 0; i < count; ++i)
			r.append(i == 0 ? QRectF(0, 0, 0.75, 1) : QRectF(0.75, (i - 1) * (1.0 / std::max(1, count - 1)), 0.25,
								      1.0 / std::max(1, count - 1)));
	} else if (id == "feature_two") {
		for (int i = 0; i < count; ++i)
			r.append(i == 0 ? QRectF(0, 0, 0.66, 1)
					: i <= 2 ? QRectF(0.66, (i - 1) * 0.5, 0.34, 0.5) : QRectF(0, 0, 1, 1));
	} else if (id == "bg_two" || id == "bg_three" || id == "bg_stack_two" || id == "bg_pip") {
		// Item 0 fills the canvas as the background; the cameras float on it with margins.
		QVector<QRectF> windows;
		if (id == "bg_two")
			windows = {QRectF(0.05, 0.22, 0.43, 0.56), QRectF(0.52, 0.22, 0.43, 0.56)};
		else if (id == "bg_three")
			windows = {QRectF(0.04, 0.28, 0.293, 0.44), QRectF(0.3535, 0.28, 0.293, 0.44),
				   QRectF(0.667, 0.28, 0.293, 0.44)};
		else if (id == "bg_stack_two")
			windows = {QRectF(0.06, 0.08, 0.88, 0.4), QRectF(0.06, 0.52, 0.88, 0.4)};
		else // bg_pip: screen large, camera in the corner
			windows = {QRectF(0.04, 0.06, 0.70, 0.88), QRectF(0.77, 0.62, 0.20, 0.32)};
		for (int i = 0; i < count; ++i)
			r.append(i == 0 ? QRectF(0, 0, 1, 1) : i <= windows.size() ? windows[i - 1] : QRectF(0, 0, 1, 1));
	} else if (id.startsWith("tv_")) {
		// Layer 0 fills the canvas; the windows keep the lower fifth free for
		// lower thirds and tickers.
		QVector<QRectF> w;
		if (id == "tv_interview")
			w = {QRectF(0.045, 0.10, 0.44, 0.62), QRectF(0.515, 0.10, 0.44, 0.62)};
		else if (id == "tv_anchor_screen") // screen (16:9) right, presenter left
			w = {QRectF(0.36, 0.08, 0.60, 0.60), QRectF(0.04, 0.20, 0.29, 0.48)};
		else if (id == "tv_debate3")
			w = {QRectF(0.04, 0.12, 0.29, 0.56), QRectF(0.355, 0.12, 0.29, 0.56), QRectF(0.67, 0.12, 0.29, 0.56)};
		else if (id == "tv_call4")
			w = {QRectF(0.12, 0.05, 0.375, 0.36), QRectF(0.505, 0.05, 0.375, 0.36), QRectF(0.12, 0.43, 0.375, 0.36),
			     QRectF(0.505, 0.43, 0.375, 0.36)};
		else if (id == "tv_pip_frame")
			w = {QRectF(0.715, 0.05, 0.25, 0.25)};
		else if (id == "tv_v_interview")
			w = {QRectF(0.05, 0.05, 0.90, 0.33), QRectF(0.05, 0.41, 0.90, 0.33)};
		else if (id == "tv_v_anchor_screen")
			w = {QRectF(0.04, 0.06, 0.92, 0.29), QRectF(0.12, 0.39, 0.76, 0.36)};
		else if (id == "tv_v_debate3")
			w = {QRectF(0.06, 0.04, 0.88, 0.225), QRectF(0.06, 0.285, 0.88, 0.225), QRectF(0.06, 0.53, 0.88, 0.225)};
		else if (id == "tv_v_call4")
			w = {QRectF(0.04, 0.08, 0.45, 0.30), QRectF(0.51, 0.08, 0.45, 0.30), QRectF(0.04, 0.40, 0.45, 0.30),
			     QRectF(0.51, 0.40, 0.45, 0.30)};
		else // tv_v_pip: 16:9 window at the top
			w = {QRectF(0.06, 0.05, 0.50, 0.158)};
		for (int i = 0; i < count; ++i)
			r.append(i == 0 ? QRectF(0, 0, 1, 1) : i <= w.size() ? w[i - 1] : QRectF(0, 0, 1, 1));
	} else if (id == "stack_two" || id == "stack_three") {
		const int n = id == "stack_two" ? 2 : 3;
		for (int i = 0; i < count; ++i)
			r.append(i < n ? QRectF(0, double(i) / n, 1, 1.0 / n) : QRectF(0, 0, 1, 1));
	} else { // full
		for (int i = 0; i < count; ++i)
			r.append(QRectF(m, m, 1 - 2 * m, 1 - 2 * m));
	}
	return r;
}

QStringList audioSafetyWarnings(const StudioProfile &p)
{
	QStringList w;
	// 1) Same physical device captured twice.
	QMap<QString, QString> seen;
	for (const auto &s : p.sources) {
		if ((s.kind != SourceKind::AudioInput && s.kind != SourceKind::AudioOutput) || s.device.id.isEmpty())
			continue;
		const QString k = kindToString(s.kind) + QLatin1Char('|') + s.device.id;
		if (seen.contains(k))
			w.append(QStringLiteral("“%1” e “%2” capturam o mesmo dispositivo: o áudio será duplicado.")
					 .arg(seen.value(k), s.name));
		else
			seen.insert(k, s.name);
	}
	// 2) Monitoring while the computer playback is captured into the program:
	//    monitored audio comes back through the desktop capture → echo/feedback.
	bool desktopToProgram = false;
	QString desktopName;
	for (const auto &s : p.sources)
		if (s.kind == SourceKind::AudioOutput && s.audio.toProgram && !s.audio.muted) {
			desktopToProgram = true;
			desktopName = s.name;
		}
	if (desktopToProgram) {
		for (const auto &s : p.sources)
			if (s.audio.monitor != MonitorMode::Off && s.kind != SourceKind::AudioOutput)
				w.append(QStringLiteral("“%1” está em monitoramento e “%2” captura o áudio do computador: "
							"use fones ou um dispositivo de monitoramento diferente para evitar eco.")
						 .arg(s.name, desktopName));
	}
	// 3) Monitoring the desktop capture itself is a direct loop.
	for (const auto &s : p.sources)
		if (s.kind == SourceKind::AudioOutput && s.audio.monitor != MonitorMode::Off)
			w.append(QStringLiteral("Monitorar “%1” cria realimentação (o áudio do PC volta para si mesmo).").arg(s.name));
	return w;
}

double dbToMul(double db)
{
	return db <= -100.0 ? 0.0 : std::pow(10.0, db / 20.0);
}
double mulToDb(double mul)
{
	return mul <= 0.0 ? -100.0 : 20.0 * std::log10(mul);
}

// Piecewise taper: top 75% of travel covers -30..+10 dB linearly in dB,
// lower 25% covers -100..-30 dB (fine control where it matters).
double faderToDb(double pos)
{
	pos = std::clamp(pos, 0.0, 1.0);
	if (pos <= 0.0)
		return -100.0;
	if (pos >= 0.25)
		return -30.0 + (pos - 0.25) / 0.75 * 40.0;
	return -100.0 + pos / 0.25 * 70.0;
}
double dbToFader(double db)
{
	if (db <= -100.0)
		return 0.0;
	if (db >= -30.0)
		return std::clamp(0.25 + (db + 30.0) / 40.0 * 0.75, 0.0, 1.0);
	return std::clamp((db + 100.0) / 70.0 * 0.25, 0.0, 0.25);
}

} // namespace ms
