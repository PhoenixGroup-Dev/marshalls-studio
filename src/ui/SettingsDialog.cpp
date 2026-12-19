#include "SettingsDialog.h"

#include "Engine.h"
#include "Log.h"
#include "Outputs.h"
#include "Planning.h"
#include "SecretStore.h"
#include "ShortcutMap.h"
#include "Studio.h"
#include "Theme.h"

#include <algorithm>
#include <obs.h>

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QGroupBox>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStorageInfo>
#include <QTabWidget>
#include <QTableWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace ms {

namespace {

QLabel *hint(const QString &t)
{
	auto *l = new QLabel(t);
	l->setWordWrap(true);
	l->setStyleSheet(QStringLiteral("color:%1;font-size:8pt").arg(theme::hex(theme::text3)));
	return l;
}

QSpinBox *spin(int lo, int hi, int val, const QString &suffix = {}, int step = 1)
{
	auto *s = new QSpinBox;
	s->setRange(lo, hi);
	s->setValue(val);
	s->setSuffix(suffix);
	s->setSingleStep(step);
	return s;
}

QComboBox *resolutionCombo(int w, int h)
{
	auto *c = new QComboBox;
	c->setEditable(true);
	for (const QSize &s : {QSize(3840, 2160), QSize(2560, 1440), QSize(1920, 1080), QSize(1600, 900), QSize(1280, 720),
			       QSize(1024, 576), QSize(854, 480), QSize(640, 360), QSize(1080, 1920), QSize(720, 1280),
			       QSize(1080, 1080), QSize(720, 720), QSize(1080, 1350), QSize(864, 1080)})
		c->addItem(QStringLiteral("%1x%2").arg(s.width()).arg(s.height()));
	c->setCurrentText(QStringLiteral("%1x%2").arg(w).arg(h));
	return c;
}

bool parseRes(const QString &t, int *w, int *h)
{
	const QStringList p = t.toLower().split('x');
	if (p.size() != 2)
		return false;
	bool a = false, b = false;
	*w = p[0].trimmed().toInt(&a);
	*h = p[1].trimmed().toInt(&b);
	return a && b && *w >= 320 && *h >= 180 && *w <= 7680 && *h <= 4320;
}

QComboBox *encoderCombo(const QString &current)
{
	auto *c = new QComboBox;
	c->addItem(QStringLiteral("Automático (hardware quando disponível)"), QString());
	for (const auto &e : OutputManager::availableVideoEncoders())
		c->addItem(e.label, e.id);
	c->setCurrentIndex(std::max(0, c->findData(current)));
	return c;
}

} // namespace

SettingsDialog::SettingsDialog(Studio *studio, int tab, QWidget *parent) : QDialog(parent), m_studio(studio)
{
	setWindowTitle(QStringLiteral("Configurações — perfil “%1”").arg(studio->profile().name));
	resize(760, 620);
	auto *v = new QVBoxLayout(this);
	m_tabs = new QTabWidget;
	m_tabs->addTab(buildVideo(), QStringLiteral("Vídeo"));
	m_tabs->addTab(buildRecording(), QStringLiteral("Gravação"));
	m_tabs->addTab(buildStreaming(), QStringLiteral("Transmissão"));
	m_tabs->addTab(buildAudio(), QStringLiteral("Áudio"));
	m_tabs->addTab(buildShortcuts(), QStringLiteral("Atalhos"));
	m_tabs->addTab(buildInterface(), QStringLiteral("Interface"));
	m_tabs->addTab(buildDiagnostics(), QStringLiteral("Diagnóstico"));
	m_tabs->setCurrentIndex(tab);
	v->addWidget(m_tabs, 1);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	v->addWidget(buttons);
}

QWidget *SettingsDialog::buildVideo()
{
	const VideoSettings &vs = m_studio->profile().video;
	auto *w = new QWidget;
	auto *f = new QFormLayout(w);
	m_base = resolutionCombo(vs.baseWidth, vs.baseHeight);
	m_output = resolutionCombo(vs.outputWidth, vs.outputHeight);

	// Production format: fills both resolutions with the right proportions.
	struct Format {
		const char *label;
		QSize base, output;
	};
	static const Format formats[] = {
		{"16:9 — horizontal (YouTube, Facebook, TV)", {1920, 1080}, {1280, 720}},
		{"9:16 — vertical (Reels, Stories, TikTok, Shorts, Instagram Live)", {1080, 1920}, {720, 1280}},
		{"1:1 — quadrado", {1080, 1080}, {720, 720}},
		{"4:5 — retrato (feed)", {1080, 1350}, {864, 1080}},
	};
	auto *format = new QComboBox;
	for (const auto &fm : formats)
		format->addItem(QString::fromUtf8(fm.label), QList<QVariant>{fm.base, fm.output});
	format->addItem(QStringLiteral("Personalizado"));
	auto syncFormat = [format, this] {
		int w = 0, h = 0;
		int idx = format->count() - 1;
		if (parseRes(m_base->currentText(), &w, &h)) {
			for (int i = 0; i < format->count() - 1; ++i) {
				const QSize b = format->itemData(i).toList().value(0).toSize();
				if (std::abs(double(w) / h - double(b.width()) / b.height()) < 0.01)
					idx = i;
			}
		}
		format->blockSignals(true);
		format->setCurrentIndex(idx);
		format->blockSignals(false);
	};
	syncFormat();
	// Output quality as a choice: the output resolution follows the production
	// format (no typing), as a fraction of the canvas.
	auto *quality = new QComboBox;
	quality->addItem(QStringLiteral("Máxima — igual à produção (ex.: 1080p)"), 1.0);
	quality->addItem(QStringLiteral("Equilibrada — 720p (mais leve para o computador e a internet)"), 2.0 / 3.0);
	quality->addItem(QStringLiteral("Leve — 480p (internet fraca)"), 4.0 / 9.0);
	quality->addItem(QStringLiteral("Personalizada"));
	auto scaled = [](const QSize &b, double k) {
		auto even = [](double v) { return std::max(2, int(std::lround(v / 2.0)) * 2); };
		return QSize(even(b.width() * k), even(b.height() * k));
	};
	auto syncQuality = [this, quality, scaled] {
		int bw = 0, bh = 0, ow = 0, oh = 0;
		int idx = quality->count() - 1;
		if (parseRes(m_base->currentText(), &bw, &bh) && parseRes(m_output->currentText(), &ow, &oh)) {
			for (int i = 0; i < quality->count() - 1; ++i) {
				const QSize o = scaled(QSize(bw, bh), quality->itemData(i).toDouble());
				if (std::abs(o.width() - ow) <= 2 && std::abs(o.height() - oh) <= 2)
					idx = i;
			}
		}
		quality->blockSignals(true);
		quality->setCurrentIndex(idx);
		quality->blockSignals(false);
	};
	auto applyQuality = [this, quality, scaled] {
		const QVariant k = quality->currentData();
		int bw = 0, bh = 0;
		if (!k.isValid() || !parseRes(m_base->currentText(), &bw, &bh))
			return; // "Personalizada": keep what is typed
		const QSize o = scaled(QSize(bw, bh), k.toDouble());
		m_output->setCurrentText(QStringLiteral("%1x%2").arg(o.width()).arg(o.height()));
	};
	syncQuality();
	connect(quality, &QComboBox::activated, this, applyQuality);
	connect(format, &QComboBox::activated, this, [this, format, quality, applyQuality](int i) {
		const QList<QVariant> d = format->itemData(i).toList();
		if (d.size() != 2)
			return;
		const QSize b = d[0].toSize();
		int level = quality->currentIndex(); // keep the same level in the new format
		if (!quality->currentData().isValid())
			level = 1; // custom output: back to the balanced default
		m_base->setCurrentText(QStringLiteral("%1x%2").arg(b.width()).arg(b.height()));
		quality->setCurrentIndex(level);
		applyQuality();
	});
	connect(m_base, &QComboBox::currentTextChanged, this, syncFormat);
	connect(m_base, &QComboBox::currentTextChanged, this, syncQuality);
	connect(m_output, &QComboBox::currentTextChanged, this, syncQuality);
	f->addRow(QStringLiteral("Formato da produção"), format);
	f->addRow(QStringLiteral("Qualidade da saída (live e gravação)"), quality);
	m_fps = new QComboBox;
	const QList<QPair<QString, QPair<int, int>>> rates = {{"24", {24, 1}},        {"25", {25, 1}},
							      {"29.97", {30000, 1001}}, {"30", {30, 1}},
							      {"50", {50, 1}},        {"59.94", {60000, 1001}},
							      {"60", {60, 1}}};
	for (const auto &r : rates)
		m_fps->addItem(r.first, QList<QVariant>{r.second.first, r.second.second});
	for (int i = 0; i < m_fps->count(); ++i) {
		const auto d = m_fps->itemData(i).toList();
		if (d[0].toInt() == vs.fpsNum && d[1].toInt() == vs.fpsDen)
			m_fps->setCurrentIndex(i);
	}
	f->addRow(QStringLiteral("Resolução da composição (canvas)"), m_base);
	f->addRow(QStringLiteral("Resolução de saída (gravação/transmissão)"), m_output);
	m_output->setToolTip(QStringLiteral("Preenchida pela “Qualidade da saída”; digite aqui só para um valor fora da lista."));
	f->addRow(QStringLiteral("Quadros por segundo"), m_fps);
	m_videoNote = hint(QStringLiteral(
		"Qualidade Máxima (1080p) pede bitrate de 6000 kb/s na transmissão e upload suficiente para todos os destinos; "
		"Equilibrada (720p) funciona bem com 4500 kb/s. Equipamento de referência (Core i5-10210U, Intel UHD): "
		"1080p a 30 fps com Quick Sync; 1080p60 ou codificação por CPU (x264) tende a sobrecarregar esse hardware. "
		"A alteração só é permitida com gravação e transmissão encerradas."));
	f->addRow(m_videoNote);
	f->addRow(hint(QStringLiteral(
		"O formato vale para tudo ao mesmo tempo: monitor, gravação e todos os destinos de transmissão. "
		"Para alternar entre programas horizontais e verticais, crie um perfil para cada formato "
		"(seletor “Perfil” no topo). As composições guardam posições proporcionais: ao trocar o formato, "
		"revise-as no editor (há layouts prontos para vertical).")));
	return w;
}

QWidget *SettingsDialog::buildRecording()
{
	const RecordingSettings &r = m_studio->profile().recording;
	auto *w = new QWidget;
	auto *f = new QFormLayout(w);
	auto *folderRow = new QHBoxLayout;
	m_recFolder = new QLineEdit(r.folder.isEmpty() ? OutputManager::defaultRecordingFolder() : r.folder);
	auto *browse = new QPushButton(QStringLiteral("Procurar…"));
	auto *open = new QPushButton(QStringLiteral("Abrir"));
	folderRow->addWidget(m_recFolder, 1);
	folderRow->addWidget(browse);
	folderRow->addWidget(open);
	f->addRow(QStringLiteral("Pasta"), folderRow);
	connect(browse, &QPushButton::clicked, this, [this] {
		const QString d = QFileDialog::getExistingDirectory(this, QString(), m_recFolder->text());
		if (!d.isEmpty())
			m_recFolder->setText(d);
	});
	connect(open, &QPushButton::clicked, this, [this] {
		QDir().mkpath(m_recFolder->text());
		QDesktopServices::openUrl(QUrl::fromLocalFile(m_recFolder->text()));
	});
	m_recPattern = new QLineEdit(r.filenamePattern);
	f->addRow(QStringLiteral("Nome do arquivo (%1 = data/hora)"), m_recPattern);
	m_recContainer = new QComboBox;
	m_recContainer->addItem(QStringLiteral("MKV — resistente a falhas (recomendado)"), "mkv");
	m_recContainer->addItem(QStringLiteral("MP4 — compatível, mas arquivo se perde em queda de energia"), "mp4");
	m_recContainer->addItem(QStringLiteral("MOV"), "mov");
	m_recContainer->setCurrentIndex(std::max(0, m_recContainer->findData(r.container)));
	f->addRow(QStringLiteral("Formato"), m_recContainer);
	m_recRemux = new QCheckBox(QStringLiteral("Ao encerrar, criar cópia MP4 do arquivo MKV"));
	m_recRemux->setChecked(r.remuxToMp4);
	f->addRow(QString(), m_recRemux);
	m_recEncoder = encoderCombo(r.encoder.encoderId);
	f->addRow(QStringLiteral("Codificador"), m_recEncoder);
	m_recRc = new QComboBox;
	m_recRc->addItem(QStringLiteral("Qualidade constante (CRF/CQP)"), "CRF");
	m_recRc->addItem(QStringLiteral("Bitrate constante (CBR)"), "CBR");
	m_recRc->addItem(QStringLiteral("Bitrate variável (VBR)"), "VBR");
	m_recRc->setCurrentIndex(std::max(0, m_recRc->findData(rateControlToString(r.encoder.rateControl))));
	f->addRow(QStringLiteral("Controle de taxa"), m_recRc);
	m_recCrf = spin(0, 51, r.encoder.crf);
	m_recCrf->setToolTip(QStringLiteral("Menor = melhor qualidade e arquivos maiores (18–23 é típico)"));
	f->addRow(QStringLiteral("Qualidade (CRF/CQP)"), m_recCrf);
	m_recBitrate = spin(500, 100000, r.encoder.videoBitrateKbps, QStringLiteral(" kbps"), 500);
	f->addRow(QStringLiteral("Bitrate de vídeo"), m_recBitrate);
	m_recPreset = new QComboBox;
	for (const char *p : {"ultrafast", "superfast", "veryfast", "faster", "fast", "medium"})
		m_recPreset->addItem(QString::fromLatin1(p), QString::fromLatin1(p));
	m_recPreset->setCurrentIndex(std::max(0, m_recPreset->findData(r.encoder.preset)));
	f->addRow(QStringLiteral("Preset x264 (CPU)"), m_recPreset);
	m_recAudio = spin(64, 320, r.encoder.audioBitrateKbps, QStringLiteral(" kbps"), 32);
	f->addRow(QStringLiteral("Bitrate de áudio (por trilha)"), m_recAudio);
	m_recIsolated = new QCheckBox(QStringLiteral("Trilhas isoladas: trilha 1 = programa, 2–6 = cada microfone"));
	m_recIsolated->setChecked(r.isolatedTracks);
	f->addRow(QString(), m_recIsolated);
	m_recShare = new QCheckBox(QStringLiteral("Reutilizar o codificador da transmissão quando ela estiver ativa (economiza CPU)"));
	m_recShare->setChecked(r.shareStreamEncoder);
	f->addRow(QString(), m_recShare);
	m_recMinFree = spin(100, 1000000, r.minFreeMb, QStringLiteral(" MB"), 256);
	f->addRow(QStringLiteral("Encerrar com espaço livre abaixo de"), m_recMinFree);
	m_diskLabel = new QLabel;
	m_diskLabel->setWordWrap(true);
	f->addRow(QStringLiteral("Estimativa"), m_diskLabel);
	for (auto *s : {m_recBitrate, m_recCrf, m_recAudio, m_recMinFree})
		connect(s, &QSpinBox::valueChanged, this, &SettingsDialog::updateDiskEstimate);
	connect(m_recRc, &QComboBox::currentIndexChanged, this, &SettingsDialog::updateDiskEstimate);
	connect(m_recFolder, &QLineEdit::textChanged, this, &SettingsDialog::updateDiskEstimate);
	updateDiskEstimate();
	return w;
}

RecordingSettings SettingsDialog::recordingFromUi() const
{
	RecordingSettings r = m_studio->profile().recording;
	r.folder = m_recFolder->text().trimmed();
	r.filenamePattern = m_recPattern->text().contains("%1") ? m_recPattern->text() : m_recPattern->text() + " %1";
	r.container = m_recContainer->currentData().toString();
	r.remuxToMp4 = m_recRemux->isChecked();
	r.encoder.encoderId = m_recEncoder->currentData().toString();
	r.encoder.rateControl = rateControlFromString(m_recRc->currentData().toString());
	r.encoder.crf = m_recCrf->value();
	r.encoder.videoBitrateKbps = m_recBitrate->value();
	r.encoder.preset = m_recPreset->currentData().toString();
	r.encoder.audioBitrateKbps = m_recAudio->value();
	r.isolatedTracks = m_recIsolated->isChecked();
	r.shareStreamEncoder = m_recShare->isChecked();
	r.minFreeMb = m_recMinFree->value();
	return r;
}

void SettingsDialog::updateDiskEstimate()
{
	const RecordingSettings r = recordingFromUi();
	QString folder = r.folder;
	while (!folder.isEmpty() && !QFileInfo::exists(folder))
		folder = QFileInfo(folder).absolutePath() == folder ? QString() : QFileInfo(folder).absolutePath();
	const QStorageInfo st(folder.isEmpty() ? QDir::homePath() : folder);
	const VideoSettings &v = m_studio->profile().video;
	const int tracks = 1 + (r.isolatedTracks ? int(m_studio->engine().isolatedTrackSources().size()) : 0);
	const DiskEstimate e = estimateDisk(r, v.outputWidth, v.outputHeight, double(v.fpsNum) / v.fpsDen, tracks, st.bytesAvailable());
	m_recCrf->setEnabled(r.encoder.rateControl == RateControl::CRF);
	m_recBitrate->setEnabled(r.encoder.rateControl != RateControl::CRF);
	m_diskLabel->setText(QStringLiteral("~%1 MB/min (%2 trilha(s) de áudio) · %3 GB livres em %4 · ~%5 de gravação")
				     .arg(e.mbPerMinute, 0, 'f', 0)
				     .arg(tracks)
				     .arg(double(st.bytesAvailable()) / (1024.0 * 1024 * 1024), 0, 'f', 1)
				     .arg(st.rootPath())
				     .arg(e.minutesRemaining >= 120 ? QStringLiteral("%1 h").arg(e.minutesRemaining / 60, 0, 'f', 1)
								    : QStringLiteral("%1 min").arg(int(e.minutesRemaining))));
	m_diskLabel->setStyleSheet(QStringLiteral("color:%1").arg(theme::hex(e.warn ? theme::warning : theme::text2)));
}

QWidget *SettingsDialog::buildStreaming()
{
	const StreamSettings &s = m_studio->profile().stream;
	m_dests = s.destinations;
	for (const auto &d : m_dests)
		m_destKeys.insert(d.uid, m_studio->streamKey(d.uid));

	auto *w = new QWidget;
	auto *outer = new QVBoxLayout(w);

	// ---- destinations -------------------------------------------------------
	auto *destBox = new QGroupBox(QStringLiteral("Destinos (transmitidos ao mesmo tempo; o vídeo é codificado uma vez só)"));
	auto *dh = new QHBoxLayout(destBox);
	auto *listCol = new QVBoxLayout;
	m_destList = new QListWidget;
	m_destList->setMaximumWidth(220);
	m_destList->setToolTip(QStringLiteral("Marque os destinos que entram no ar ao clicar em TRANSMITIR"));
	listCol->addWidget(m_destList, 1);
	auto *listBtns = new QHBoxLayout;
	auto *add = new QPushButton(QStringLiteral("Adicionar"));
	auto *remove = new QPushButton(QStringLiteral("Remover"));
	listBtns->addWidget(add);
	listBtns->addWidget(remove);
	listCol->addLayout(listBtns);
	dh->addLayout(listCol);

	m_destEditor = new QWidget;
	auto *f = new QFormLayout(m_destEditor);
	m_destName = new QLineEdit;
	m_destName->setPlaceholderText(QStringLiteral("ex.: YouTube do canal"));
	f->addRow(QStringLiteral("Nome"), m_destName);
	m_platform = new QComboBox;
	for (const auto &p : platformPresets())
		m_platform->addItem(p.label, p.id);
	f->addRow(QStringLiteral("Plataforma"), m_platform);
	m_server = new QComboBox;
	m_server->setEditable(true);
	f->addRow(QStringLiteral("Servidor (URL)"), m_server);
	auto *keyRow = new QHBoxLayout;
	m_key = new QLineEdit;
	m_key->setEchoMode(QLineEdit::Password);
	auto *show = new QPushButton(QStringLiteral("Mostrar"));
	show->setCheckable(true);
	connect(show, &QPushButton::toggled, this,
		[this](bool on) { m_key->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password); });
	keyRow->addWidget(m_key, 1);
	keyRow->addWidget(show);
	f->addRow(QStringLiteral("Chave de transmissão"), keyRow);
	f->addRow(hint(QStringLiteral("Instagram e Facebook costumam gerar uma chave nova a cada live: cole a chave atual "
				      "antes de transmitir. ")
		       + (SecretStore::isEncrypted()
				  ? QStringLiteral("As chaves ficam criptografadas (DPAPI do Windows), fora do perfil e dos logs.")
				  : QStringLiteral("As chaves ficam em arquivo acessível só ao usuário, fora do perfil e dos logs."))));
	dh->addWidget(m_destEditor, 1);
	outer->addWidget(destBox);

	connect(m_destList, &QListWidget::currentRowChanged, this, [this](int row) {
		storeDestination();
		loadDestination(row);
	});
	connect(m_destList, &QListWidget::itemChanged, this, [this](QListWidgetItem *it) {
		const int row = m_destList->row(it);
		if (row >= 0 && row < m_dests.size() && !m_loadingDest) {
			m_dests[row].enabled = it->checkState() == Qt::Checked;
			validateStream();
		}
	});
	connect(add, &QPushButton::clicked, this, [this] {
		if (m_dests.size() >= StreamSettings::kMaxDestinations) {
			QMessageBox::information(this, windowTitle(),
						 QStringLiteral("Até %1 destinos.").arg(StreamSettings::kMaxDestinations));
			return;
		}
		storeDestination();
		StreamDestination d;
		d.uid = newUid("dst");
		d.keyRef = QStringLiteral("stream-key-") + d.uid;
		d.platform = "youtube";
		d.name = QStringLiteral("Destino %1").arg(m_dests.size() + 1);
		d.server = findPlatform(d.platform)->servers.value(0);
		m_dests.append(d);
		m_destRow = -1;
		rebuildDestinationList();
		m_destList->setCurrentRow(int(m_dests.size()) - 1);
		m_destName->setFocus();
		m_destName->selectAll();
	});
	connect(remove, &QPushButton::clicked, this, [this] {
		const int row = m_destList->currentRow();
		if (row < 0 || row >= m_dests.size())
			return;
		if (m_studio->isDestinationRunning(m_dests[row].uid)) {
			QMessageBox::information(this, windowTitle(), QStringLiteral("Encerre a transmissão desse destino antes de removê-lo."));
			return;
		}
		m_destKeys.remove(m_dests[row].uid);
		m_dests.removeAt(row);
		m_destRow = -1;
		rebuildDestinationList();
		m_destList->setCurrentRow(std::min(row, int(m_dests.size()) - 1));
		validateStream();
	});
	connect(m_platform, &QComboBox::activated, this, [this] {
		const PlatformPreset *p = findPlatform(m_platform->currentData().toString());
		m_server->clear();
		if (p)
			m_server->addItems(p->servers);
		if (p && !p->servers.isEmpty())
			m_server->setCurrentText(p->servers.first());
		if (m_destName->text().startsWith(QStringLiteral("Destino ")) && p && p->id != QLatin1String("custom"))
			m_destName->setText(p->label);
		storeDestination();
		validateStream();
	});
	connect(m_destName, &QLineEdit::textEdited, this, [this] {
		storeDestination();
		if (m_destRow >= 0 && m_destRow < m_destList->count()) {
			m_loadingDest = true;
			m_destList->item(m_destRow)->setText(m_dests[m_destRow].name);
			m_loadingDest = false;
		}
	});
	connect(m_server, &QComboBox::currentTextChanged, this, [this] {
		storeDestination();
		validateStream();
	});
	connect(m_key, &QLineEdit::textEdited, this, [this] {
		storeDestination();
		validateStream();
	});

	// ---- shared encoding and network settings --------------------------------
	auto *encBox = new QGroupBox(QStringLiteral("Codificação e rede (iguais para todos os destinos)"));
	auto *ef = new QFormLayout(encBox);
	m_streamEncoder = encoderCombo(s.encoder.encoderId);
	ef->addRow(QStringLiteral("Codificador"), m_streamEncoder);
	m_streamBitrate = spin(300, 51000, s.encoder.videoBitrateKbps, QStringLiteral(" kbps"), 250);
	ef->addRow(QStringLiteral("Bitrate de vídeo (CBR)"), m_streamBitrate);
	m_streamAudio = spin(64, 320, s.encoder.audioBitrateKbps, QStringLiteral(" kbps"), 32);
	ef->addRow(QStringLiteral("Bitrate de áudio"), m_streamAudio);
	m_keyint = spin(1, 10, std::max(1, s.encoder.keyframeSec), QStringLiteral(" s"));
	ef->addRow(QStringLiteral("Intervalo de keyframe"), m_keyint);
	m_delay = spin(0, 120, s.delaySec, QStringLiteral(" s"));
	m_delay->setSpecialValueText(QStringLiteral("Sem atraso"));
	ef->addRow(QStringLiteral("Atraso intencional"), m_delay);
	m_delayPreserve = new QCheckBox(QStringLiteral("Manter o ponto de atraso ao reconectar"));
	m_delayPreserve->setChecked(s.delayPreserve);
	ef->addRow(QString(), m_delayPreserve);
	m_retries = spin(0, 1000, s.reconnectRetries);
	m_retryDelay = spin(1, 60, s.reconnectDelaySec, QStringLiteral(" s"));
	auto *rec = new QHBoxLayout;
	rec->addWidget(m_retries);
	rec->addWidget(new QLabel(QStringLiteral("tentativas, intervalo")));
	rec->addWidget(m_retryDelay);
	ef->addRow(QStringLiteral("Reconexão automática"), rec);
	outer->addWidget(encBox);
	m_streamIssues = new QLabel;
	m_streamIssues->setWordWrap(true);
	outer->addWidget(m_streamIssues);
	outer->addStretch(1);
	connect(m_streamBitrate, &QSpinBox::valueChanged, this, &SettingsDialog::validateStream);
	connect(m_streamAudio, &QSpinBox::valueChanged, this, &SettingsDialog::validateStream);
	connect(m_keyint, &QSpinBox::valueChanged, this, &SettingsDialog::validateStream);
	connect(m_delay, &QSpinBox::valueChanged, this, &SettingsDialog::validateStream);

	rebuildDestinationList();
	m_destList->setCurrentRow(m_dests.isEmpty() ? -1 : 0);
	loadDestination(m_destList->currentRow());
	validateStream();
	return w;
}

void SettingsDialog::rebuildDestinationList()
{
	m_loadingDest = true;
	m_destList->clear();
	for (const auto &d : m_dests) {
		auto *it = new QListWidgetItem(d.name.isEmpty() ? d.platform : d.name);
		it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
		it->setCheckState(d.enabled ? Qt::Checked : Qt::Unchecked);
		if (m_studio->isDestinationRunning(d.uid))
			it->setText(it->text() + QStringLiteral("  (no ar)"));
		m_destList->addItem(it);
	}
	m_loadingDest = false;
}

void SettingsDialog::loadDestination(int row)
{
	m_destRow = row;
	const bool valid = row >= 0 && row < m_dests.size();
	m_destEditor->setEnabled(valid);
	m_loadingDest = true;
	if (!valid) {
		m_destName->clear();
		m_server->clear();
		m_key->clear();
		m_loadingDest = false;
		return;
	}
	const StreamDestination &d = m_dests[row];
	m_destName->setText(d.name);
	m_platform->setCurrentIndex(std::max(0, m_platform->findData(d.platform)));
	m_server->clear();
	if (const PlatformPreset *p = findPlatform(d.platform))
		m_server->addItems(p->servers);
	m_server->setCurrentText(d.server);
	m_key->setText(m_destKeys.value(d.uid));
	// A running destination keeps its connection settings until it stops.
	const bool running = m_studio->isDestinationRunning(d.uid);
	m_platform->setEnabled(!running);
	m_server->setEnabled(!running);
	m_key->setEnabled(!running);
	m_loadingDest = false;
}

void SettingsDialog::storeDestination()
{
	if (m_loadingDest || m_destRow < 0 || m_destRow >= m_dests.size())
		return;
	StreamDestination &d = m_dests[m_destRow];
	d.name = m_destName->text().trimmed();
	d.platform = m_platform->currentData().toString();
	d.server = m_server->currentText().trimmed();
	m_destKeys.insert(d.uid, m_key->text().trimmed());
}

StreamSettings SettingsDialog::streamFromUi() const
{
	StreamSettings s = m_studio->profile().stream;
	s.destinations = m_dests;
	s.encoder.encoderId = m_streamEncoder->currentData().toString();
	s.encoder.rateControl = RateControl::CBR;
	s.encoder.videoBitrateKbps = m_streamBitrate->value();
	s.encoder.audioBitrateKbps = m_streamAudio->value();
	s.encoder.keyframeSec = m_keyint->value();
	s.delaySec = m_delay->value();
	s.delayPreserve = m_delayPreserve->isChecked();
	s.reconnectRetries = m_retries->value();
	s.reconnectDelaySec = m_retryDelay->value();
	return s;
}

void SettingsDialog::validateStream()
{
	QStringList lines;
	for (const auto &i : ms::validateStream(streamFromUi(), m_destKeys, m_studio->profile().video))
		lines << QStringLiteral("<span style='color:%1'>%2 %3</span>")
				 .arg(theme::hex(i.severity == ValidationIssue::Severity::Error ? theme::failure : theme::warning),
				      i.severity == ValidationIssue::Severity::Error ? QStringLiteral("Erro:") : QStringLiteral("Aviso:"),
				      i.message.toHtmlEscaped());
	m_streamIssues->setText(lines.isEmpty() ? QStringLiteral("<span style='color:%1'>Configuração válida.</span>")
							  .arg(theme::hex(theme::ok))
						: lines.join("<br>"));
}

QWidget *SettingsDialog::buildAudio()
{
	auto *w = new QWidget;
	auto *f = new QFormLayout(w);
	m_monitorDevice = new QComboBox;
	for (const auto &d : Engine::monitoringDevices())
		m_monitorDevice->addItem(d.name, QStringList{d.id, d.name});
	for (int i = 0; i < m_monitorDevice->count(); ++i)
		if (m_monitorDevice->itemData(i).toStringList().value(0) == m_studio->profile().ui.monitoringDeviceId)
			m_monitorDevice->setCurrentIndex(i);
	f->addRow(QStringLiteral("Saída de monitoramento (fones)"), m_monitorDevice);
	f->addRow(hint(QStringLiteral("Cada canal escolhe se é monitorado (botão de fone na mesa). O nível de cada canal "
				      "no monitoramento acompanha o fader do canal; o motor não oferece um volume mestre de "
				      "monitoramento separado — ajuste o volume no dispositivo de fones.")));
	f->addRow(QStringLiteral("Taxa de amostragem"), new QLabel(QStringLiteral("48 kHz, estéreo")));
	const QStringList warnings = m_studio->audioWarnings();
	auto *wl = new QLabel(warnings.isEmpty() ? QStringLiteral("Nenhum risco de eco ou captura duplicada detectado.")
						 : warnings.join("\n"));
	wl->setWordWrap(true);
	wl->setStyleSheet(QStringLiteral("color:%1").arg(theme::hex(warnings.isEmpty() ? theme::ok : theme::warning)));
	f->addRow(QStringLiteral("Verificação"), wl);
	return w;
}

QWidget *SettingsDialog::buildShortcuts()
{
	auto *w = new QWidget;
	auto *v = new QVBoxLayout(w);
	v->addWidget(hint(QStringLiteral("Clique na coluna Tecla e pressione a combinação. Atalhos em conflito ficam "
					 "desativados até serem resolvidos. Encerrar gravação/transmissão por atalho sempre pede "
					 "confirmação. Atalhos não funcionam enquanto um campo de texto está em edição.")));
	m_shortcutTable = new QTableWidget;
	m_shortcutTable->setColumnCount(3);
	m_shortcutTable->setHorizontalHeaderLabels({QStringLiteral("Ação"), QStringLiteral("Grupo"), QStringLiteral("Tecla")});
	m_shortcutTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
	m_shortcutTable->verticalHeader()->setVisible(false);
	m_shortcutTable->setSelectionMode(QAbstractItemView::NoSelection);
	const auto &cat = ShortcutMap::catalogue();
	m_shortcutTable->setRowCount(int(cat.size()));
	for (int i = 0; i < cat.size(); ++i) {
		auto *a = new QTableWidgetItem(cat[i].label);
		a->setData(Qt::UserRole, cat[i].id);
		a->setFlags(Qt::ItemIsEnabled);
		m_shortcutTable->setItem(i, 0, a);
		auto *g = new QTableWidgetItem(cat[i].category);
		g->setFlags(Qt::ItemIsEnabled);
		m_shortcutTable->setItem(i, 1, g);
		auto *edit = new QKeySequenceEdit(QKeySequence::fromString(m_studio->shortcuts().key(cat[i].id), QKeySequence::PortableText));
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
		edit->setMaximumSequenceLength(1);
#endif
		edit->setClearButtonEnabled(true);
		connect(edit, &QKeySequenceEdit::keySequenceChanged, this, [this, edit] {
			QString why;
			const QString seq = edit->keySequence().toString(QKeySequence::PortableText);
			if (ShortcutMap::isForbidden(seq, &why)) {
				edit->clear();
				m_shortcutStatus->setText(why);
			}
			refreshShortcutConflicts();
		});
		m_shortcutTable->setCellWidget(i, 2, edit);
	}
	m_shortcutTable->setColumnWidth(2, 170);
	v->addWidget(m_shortcutTable, 1);
	auto *row = new QHBoxLayout;
	m_shortcutStatus = new QLabel;
	m_shortcutStatus->setWordWrap(true);
	row->addWidget(m_shortcutStatus, 1);
	auto *reset = new QPushButton(QStringLiteral("Restaurar padrões"));
	connect(reset, &QPushButton::clicked, this, [this] {
		ShortcutMap defaults;
		for (int i = 0; i < m_shortcutTable->rowCount(); ++i) {
			auto *e = qobject_cast<QKeySequenceEdit *>(m_shortcutTable->cellWidget(i, 2));
			e->setKeySequence(QKeySequence::fromString(defaults.key(m_shortcutTable->item(i, 0)->data(Qt::UserRole).toString()),
								   QKeySequence::PortableText));
		}
		refreshShortcutConflicts();
	});
	row->addWidget(reset);
	v->addLayout(row);
	refreshShortcutConflicts();
	return w;
}

void SettingsDialog::refreshShortcutConflicts()
{
	ShortcutMap m;
	for (int i = 0; i < m_shortcutTable->rowCount(); ++i) {
		auto *e = qobject_cast<QKeySequenceEdit *>(m_shortcutTable->cellWidget(i, 2));
		m.setKey(m_shortcutTable->item(i, 0)->data(Qt::UserRole).toString(), e->keySequence().toString(QKeySequence::PortableText));
	}
	const auto conflicts = m.conflicts();
	QStringList conflictIds;
	for (const auto &ids : conflicts)
		conflictIds << ids;
	for (int i = 0; i < m_shortcutTable->rowCount(); ++i) {
		const bool bad = conflictIds.contains(m_shortcutTable->item(i, 0)->data(Qt::UserRole).toString());
		m_shortcutTable->item(i, 0)->setForeground(bad ? theme::failure : theme::text);
	}
	if (conflicts.isEmpty())
		m_shortcutStatus->setText(QStringLiteral("<span style='color:%1'>Sem conflitos.</span>").arg(theme::hex(theme::ok)));
	else
		m_shortcutStatus->setText(QStringLiteral("<span style='color:%1'>Conflito em: %2</span>")
						  .arg(theme::hex(theme::failure), QStringList(conflicts.keys()).join(", ")));
}

QWidget *SettingsDialog::buildInterface()
{
	const UiSettings &u = m_studio->profile().ui;
	auto *w = new QWidget;
	auto *f = new QFormLayout(w);
	m_columns = spin(1, 12, u.gridColumns);
	f->addRow(QStringLiteral("Colunas da grade"), m_columns);
	m_thumbWidth = spin(128, 960, u.thumbnailWidth, QStringLiteral(" px"), 32);
	f->addRow(QStringLiteral("Resolução das miniaturas"), m_thumbWidth);
	m_thumbFps = spin(1, 30, u.thumbnailFps, QStringLiteral(" qps"));
	f->addRow(QStringLiteral("Atualização das miniaturas"), m_thumbFps);
	f->addRow(hint(QStringLiteral("Miniaturas são renderizadas em baixa resolução e taxa reduzida, sem afetar a "
				      "qualidade da saída. Reduza para economizar GPU/CPU em máquinas modestas.")));
	m_hideCapture = new QCheckBox(QStringLiteral("Ocultar o Marshalls Studio das capturas de tela (evita recursão visual)"));
	m_hideCapture->setChecked(u.hideFromCapture);
#ifndef _WIN32
	m_hideCapture->setEnabled(false);
	m_hideCapture->setToolTip(QStringLiteral("Disponível somente no Windows 10 versão 2004 ou superior."));
#endif
	f->addRow(QString(), m_hideCapture);
	return w;
}

QWidget *SettingsDialog::buildDiagnostics()
{
	auto *w = new QWidget;
	auto *v = new QVBoxLayout(w);
	auto *text = new QPlainTextEdit;
	text->setReadOnly(true);
	text->setFont(theme::monoFont(8));
	QStringList lines;
	lines << QStringLiteral("Marshalls Studio %1").arg(QStringLiteral(MS_VERSION));
	lines << QStringLiteral("libobs %1 · Qt %2 · %3").arg(QString::fromLatin1(obs_get_version_string()),
							       QString::fromLatin1(qVersion()), QSysInfo::prettyProductName());
	lines << QStringLiteral("Plataforma gráfica Qt: %1").arg(QGuiApplication::platformName());
	lines << QStringLiteral("Pasta de configuração: %1").arg(m_studio->paths().configRoot);
	lines << QStringLiteral("Log atual: %1").arg(Log::instance().currentPath());
	lines << QString();
	lines << QStringLiteral("Codificadores de vídeo disponíveis:");
	for (const auto &e : OutputManager::availableVideoEncoders())
		lines << QStringLiteral("  %1  (%2)%3").arg(e.label, e.id, e.hardware ? QStringLiteral(" [hardware]") : QString());
	lines << QStringLiteral("Tipos de entrada registrados: %1").arg(Engine::registeredInputs().join(", "));
	lines << QString();
	lines << QStringLiteral("Fontes:");
	for (const auto &s : m_studio->profile().sources) {
		const SourceRuntime rt = m_studio->engine().runtime(s.uid);
		lines << QStringLiteral("  %1 [%2] %3x%4 — %5 %6")
				 .arg(s.name, kindToString(s.kind))
				 .arg(rt.width)
				 .arg(rt.height)
				 .arg(healthLabel(rt.health), rt.detail);
	}
	const OutputStats st = m_studio->engine().outputs().stats();
	lines << QString();
	lines << QStringLiteral("CPU %1% · RAM %2 MB · %3 fps · composição perdida %4 quadros · codificação descartada %5 quadros")
			 .arg(st.cpuPercent, 0, 'f', 1)
			 .arg(st.memoryMb, 0, 'f', 0)
			 .arg(st.activeFps, 0, 'f', 2)
			 .arg(st.renderLagged)
			 .arg(st.encodeSkipped);
	text->setPlainText(lines.join('\n'));
	v->addWidget(text, 1);
	auto *row = new QHBoxLayout;
	auto *copy = new QPushButton(QStringLiteral("Copiar relatório"));
	connect(copy, &QPushButton::clicked, this, [text] { QApplication::clipboard()->setText(text->toPlainText()); });
	auto *logs = new QPushButton(QStringLiteral("Abrir pasta de logs"));
	connect(logs, &QPushButton::clicked, this,
		[] { QDesktopServices::openUrl(QUrl::fromLocalFile(Log::instance().directory())); });
	row->addWidget(copy);
	row->addWidget(logs);
	row->addStretch(1);
	v->addLayout(row);
	return w;
}

void SettingsDialog::accept()
{
	// Video
	VideoSettings v = m_studio->profile().video;
	if (!parseRes(m_base->currentText(), &v.baseWidth, &v.baseHeight) ||
	    !parseRes(m_output->currentText(), &v.outputWidth, &v.outputHeight)) {
		m_tabs->setCurrentIndex(Video);
		QMessageBox::warning(this, windowTitle(), QStringLiteral("Resolução inválida. Use o formato 1920x1080."));
		return;
	}
	v.baseWidth &= ~1;
	v.baseHeight &= ~1;
	v.outputWidth &= ~1;
	v.outputHeight &= ~1;
	const auto fps = m_fps->currentData().toList();
	v.fpsNum = fps[0].toInt();
	v.fpsDen = fps[1].toInt();
	QString err;
	if (!m_studio->applyVideo(v, &err)) {
		m_tabs->setCurrentIndex(Video);
		QMessageBox::warning(this, windowTitle(), err);
		return;
	}
	m_studio->setRecordingSettings(recordingFromUi());
	storeDestination();
	m_studio->setStreamSettings(streamFromUi());
	for (const auto &d : m_dests)
		if (m_destKeys.value(d.uid) != m_studio->streamKey(d.uid))
			m_studio->setStreamKey(d.uid, m_destKeys.value(d.uid));

	const QStringList md = m_monitorDevice->currentData().toStringList();
	if (md.size() == 2 && md[0] != m_studio->profile().ui.monitoringDeviceId)
		m_studio->setMonitoringDevice(md[0], md[1]);

	QMap<QString, QString> keys;
	for (int i = 0; i < m_shortcutTable->rowCount(); ++i) {
		auto *e = qobject_cast<QKeySequenceEdit *>(m_shortcutTable->cellWidget(i, 2));
		keys.insert(m_shortcutTable->item(i, 0)->data(Qt::UserRole).toString(),
			    e->keySequence().toString(QKeySequence::PortableText));
	}
	ShortcutMap probe;
	probe.load(keys);
	m_studio->setShortcuts(probe.overrides());

	UiSettings u = m_studio->profile().ui;
	u.gridColumns = m_columns->value();
	u.thumbnailWidth = m_thumbWidth->value();
	u.thumbnailFps = m_thumbFps->value();
	u.hideFromCapture = m_hideCapture->isChecked();
	m_studio->setUiSettings(u);
	m_studio->saveNow();
	QDialog::accept();
}

} // namespace ms
