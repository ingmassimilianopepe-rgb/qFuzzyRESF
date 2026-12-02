// SPDX-License-Identifier: GPL-3.0-or-later
#include "FuzzyDialog.h"
#include <ccPointCloud.h>
#include <QComboBox>
#include <QCoreApplication>
#include <QDataStream>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <stdexcept>

FuzzyDialog::FuzzyDialog(ccPointCloud* cloud, QWidget* parent)
    : QDialog(parent), m_cloud(cloud)
{
    setWindowTitle(tr("qFuzzyRESF 0.8.0 · Point cloud to BIM IFC"));
    setModal(true);
    resize(750, 600);
    QSettings settings;
    settings.beginGroup("qFuzzyRESF");
    auto* layout = new QVBoxLayout(this);
    auto* title = new QLabel(tr("Cloud: %1 · %2 points").arg(cloud->getName()).arg(cloud->size()));
    title->setTextFormat(Qt::PlainText);
    layout->addWidget(title);
    auto* scope = new QLabel(tr("Method 0.8: catalogue-guided wall refinement, one supported main level and additional observed surfaces. Z must be vertical. Rooms are provisional; doors and windows are not reconstructed."));
    scope->setWordWrap(true);
    layout->addWidget(scope);
    auto* form = new QFormLayout;
    QString python = qEnvironmentVariable("QFUZZYRESF_PYTHON");
    if (python.isEmpty()) python = settings.value("python", "python3").toString();
    if (!QFileInfo::exists(python)) {
        const QStringList candidates = {
            qEnvironmentVariable("LOCALAPPDATA") + "/qFuzzyRESF/.venv/Scripts/python.exe",
            QCoreApplication::applicationDirPath() + "/.venv/Scripts/python.exe",
            QCoreApplication::applicationDirPath() + "/.venv/bin/python"
        };
        for (const auto& candidate : candidates)
            if (QFileInfo::exists(candidate)) { python = candidate; break; }
    }
    m_python = new QLineEdit(python);
    m_python->setObjectName("pythonPath");
    auto* pyRow = new QHBoxLayout;
    pyRow->addWidget(m_python);
    auto* pyBrowse = new QPushButton(tr("Browse…"));
    pyRow->addWidget(pyBrowse);
    connect(pyBrowse, &QPushButton::clicked, this, [this] {
        if (m_busy) return;
        const auto path = QFileDialog::getOpenFileName(this, tr("Python environment interpreter"), m_python->text());
        if (!path.isEmpty()) m_python->setText(path);
    });
    form->addRow(tr("Python executable"), pyRow);
    m_output = new QLineEdit;
    m_output->setObjectName("outputPath");
    auto* outRow = new QHBoxLayout;
    outRow->addWidget(m_output);
    auto* outBrowse = new QPushButton(tr("Save as…"));
    outRow->addWidget(outBrowse);
    connect(outBrowse, &QPushButton::clicked, this, [this] {
        if (m_busy) return;
        QSettings config;
        auto folder = config.value("qFuzzyRESF/outputDir", QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).toString();
        auto path = QFileDialog::getSaveFileName(this, tr("New IFC model"), folder + "/FuzzyRESF_BIM.ifc", "IFC (*.ifc)", nullptr, QFileDialog::DontConfirmOverwrite);
        if (!path.isEmpty()) {
            if (!path.endsWith(".ifc", Qt::CaseInsensitive)) path += ".ifc";
            m_output->setText(path);
        }
    });
    form->addRow(tr("New IFC file"), outRow);
    m_units = new QComboBox;
    m_units->setObjectName("sourceUnits");
    m_units->addItem(tr("Metres"), 1.);
    m_units->addItem(tr("Centimetres"), .01);
    m_units->addItem(tr("Millimetres"), .001);
    m_units->setCurrentIndex(settings.value("units", 0).toInt());
    form->addRow(tr("Original coordinate units"), m_units);
    m_profile = new QComboBox;
    m_profile->setObjectName("reconstructionProfile");
    m_profile->addItem(tr("Monotone fuzzy (legacy baseline)"), "monotone");
    m_profile->addItem(tr("Evidence support (experimental)"), "evidence");
    m_profile->addItem(tr("Relational hypotheses (experimental)"), "relational");
    m_profile->addItem(tr("Geometry only (research comparison)"), "geometry_only");
    m_profile->addItem(tr("Local opposing faces: continuous (experimental)"), "experimental_local_continuous");
    m_profile->addItem(tr("Local opposing faces: fuzzy minimum (experimental)"), "experimental_local_fuzzy");
    m_profile->addItem(tr("Catalogue families: crisp (experimental)"), "experimental_catalogue_crisp");
    m_profile->addItem(tr("Catalogue 0.8: mean support (default)"), "experimental_catalogue_continuous");
    m_profile->addItem(tr("Catalogue families: fuzzy minimum (experimental)"), "experimental_catalogue_fuzzy");
    const auto selectedProfile = settings.value("profile08", "experimental_catalogue_continuous").toString();
    const int selectedIndex = m_profile->findData(selectedProfile);
    m_profile->setCurrentIndex(selectedIndex >= 0 ? selectedIndex : m_profile->findData("experimental_catalogue_continuous"));
    form->addRow(tr("Profile"), m_profile);
    m_catalogue = new QLineEdit;
    m_catalogue->setObjectName("cataloguePath");
    m_catalogue->setPlaceholderText(tr("Bundled reference catalogue (optional JSON override)"));
    auto* catalogueRow = new QHBoxLayout;
    catalogueRow->addWidget(m_catalogue);
    auto* catalogueBrowse = new QPushButton(tr("Choose JSON…"));
    catalogueRow->addWidget(catalogueBrowse);
    connect(catalogueBrowse, &QPushButton::clicked, this, [this] {
        if (m_busy) return;
        const auto path = QFileDialog::getOpenFileName(this, tr("Reference catalogue JSON"), m_catalogue->text(), "JSON (*.json)");
        if (!path.isEmpty()) m_catalogue->setText(path);
    });
    form->addRow(tr("Catalogue (catalogue profiles only)"), catalogueRow);
    m_limit = new QSpinBox;
    m_limit->setRange(1, 20);
    m_limit->setValue(3);
    m_limit->setSuffix(tr(" million"));
    form->addRow(tr("Voxel budget (higher uses more RAM)"), m_limit);
    layout->addLayout(form);
    auto* note = new QLabel(tr("CloudCompare Global Shift/Scale is restored. Processing stays on this computer. Choose a new output filename."));
    note->setWordWrap(true);
    layout->addWidget(note);
    m_progress = new QProgressBar;
    layout->addWidget(m_progress);
    m_log = new QPlainTextEdit;
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(800);
    layout->addWidget(m_log);
    auto* buttons = new QHBoxLayout;
    buttons->addStretch();
    m_start = new QPushButton(tr("Generate IFC"));
    m_start->setObjectName("generateIfc");
    m_cancel = new QPushButton(tr("Close"));
    buttons->addWidget(m_start);
    buttons->addWidget(m_cancel);
    layout->addLayout(buttons);
    connect(m_start, &QPushButton::clicked, this, &FuzzyDialog::start);
    connect(m_cancel, &QPushButton::clicked, this, &FuzzyDialog::reject);
    connect(&m_process, &QProcess::readyReadStandardOutput, this, &FuzzyDialog::readOutput);
    connect(&m_process, &QProcess::readyReadStandardError, this, [this] { log(QString::fromUtf8(m_process.readAllStandardError()).left(8192)); });
    connect(&m_process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this, &FuzzyDialog::finished);
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            log(tr("Could not start Python: %1. Select the interpreter created by INSTALL_qFuzzyRESF.cmd.").arg(m_process.errorString()));
            setBusy(false);
            m_work.reset();
        }
    });
}

FuzzyDialog::~FuzzyDialog()
{
    if (m_process.state() != QProcess::NotRunning) {
        m_process.kill();
        m_process.waitForFinished(3000);
    }
}

void FuzzyDialog::log(const QString& message) { m_log->appendPlainText(message); }

void FuzzyDialog::setBusy(bool busy)
{
    m_busy = busy;
    m_start->setEnabled(!busy);
    for (QWidget* widget : QList<QWidget*>{m_python, m_output, m_catalogue, m_units, m_profile, m_limit})
        widget->setEnabled(!busy);
    m_cancel->setText(busy ? tr("Cancel") : tr("Close"));
}

void FuzzyDialog::reject()
{
    if (!m_busy) { QDialog::reject(); return; }
    if (m_cancelled) return;
    m_cancelled = true;
    log(tr("Cancelling…"));
    m_process.terminate();
    QTimer::singleShot(3000, this, [this] {
        if (m_cancelled && m_process.state() != QProcess::NotRunning) m_process.kill();
    });
}

bool FuzzyDialog::prepareJob(QString& requestPath)
{
    if (!m_catalogue->text().trimmed().isEmpty() && !m_profile->currentData().toString().startsWith("experimental_catalogue_"))
        throw std::runtime_error("Choose a catalogue profile to use a catalogue JSON file.");
    const auto destination = QFileInfo(m_output->text()).absoluteFilePath();
    const QFileInfo output(destination);
    if (output.suffix().compare("ifc", Qt::CaseInsensitive) != 0 || !output.dir().exists())
        throw std::runtime_error("Choose an .ifc file in an existing folder.");
    if (output.exists() || QFileInfo(output.dir().filePath(output.completeBaseName() + ".fuzzyresf")).exists())
        throw std::runtime_error("Output already exists: choose a new filename.");
    m_work = std::make_unique<QTemporaryDir>(output.absolutePath() + "/.qfuzzyresf-job-XXXXXX");
    if (!m_work->isValid()) throw std::runtime_error("Could not create the temporary folder.");
    const QStringList files = {"run_pipeline.py", "fuzzyresf/__init__.py", "fuzzyresf/cli.py", "fuzzyresf/cloud.py", "fuzzyresf/inference.py", "fuzzyresf/ifc.py", "fuzzyresf/levels.py", "fuzzyresf/exterior.py", "fuzzyresf/exterior_ifc.py", "fuzzyresf/topology.py", "fuzzyresf/unified.py", "fuzzyresf/hypotheses.py", "fuzzyresf/local_pairs.py", "fuzzyresf/catalogue_semantics.py", "fuzzyresf/membership_training.py", "fuzzyresf/catalogue_default.json"};
    QDir().mkpath(m_work->filePath("fuzzyresf"));
    for (const auto& file : files) {
        QFile resource(":/CC/plugin/qFuzzyRESF/backend/" + file);
        if (!resource.copy(m_work->filePath(file))) throw std::runtime_error("Could not extract the Python engine.");
    }
    QFile binary(m_work->filePath("selected.xyz64"));
    if (!binary.open(QIODevice::WriteOnly)) throw std::runtime_error("Could not write the temporary point cloud.");
    log(tr("Exporting the selected cloud in global coordinates…"));
    const unsigned count = m_cloud->size();
    for (unsigned start = 0; start < count; start += 16384) {
        QByteArray block;
        block.reserve(16384 * 24);
        QDataStream data(&block, QIODevice::WriteOnly);
        data.setByteOrder(QDataStream::LittleEndian);
        data.setFloatingPointPrecision(QDataStream::DoublePrecision);
        for (unsigned i = start; i < std::min(count, start + 16384); ++i) {
            const CCVector3d point = m_cloud->toGlobal3d(*m_cloud->getPoint(i));
            if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z))
                throw std::runtime_error("NaN/Inf coordinates: clean the cloud first.");
            data << point.x << point.y << point.z;
        }
        if (binary.write(block) != block.size()) throw std::runtime_error("Cloud write failed (check free disk space).");
        m_progress->setValue(static_cast<int>(100. * std::min(count, start + 16384) / count));
        QCoreApplication::processEvents();
        if (m_cancelled) return false;
    }
    if (!binary.flush()) throw std::runtime_error("Cloud save failed.");
    binary.close();
    const auto& shift = m_cloud->getGlobalShift();
    QJsonObject job{
        {"schema_version", 1},
        {"input", QJsonObject{{"path", binary.fileName()}, {"format", "xyz64"}, {"count", double(count)}, {"name", m_cloud->getName()}}},
        {"output", destination}, {"work_dir", m_work->path()},
        {"meters_per_unit", m_units->currentData().toDouble()},
        {"profile", m_profile->currentData().toString()},
        {"mode", "unified"},
        {"limits", QJsonObject{{"max_voxels", m_limit->value() * 1000000}}},
        {"cloudcompare", QJsonObject{{"global_shift", QJsonArray{shift.x, shift.y, shift.z}}, {"global_scale", m_cloud->getGlobalScale()}, {"export_coordinates", "GLOBAL"}}}
    };
    if (!m_catalogue->text().trimmed().isEmpty())
        job.insert("catalogue", QFileInfo(m_catalogue->text().trimmed()).absoluteFilePath());
    requestPath = m_work->filePath("request.json");
    QFile request(requestPath);
    const auto bytes = QJsonDocument(job).toJson();
    if (!request.open(QIODevice::WriteOnly) || request.write(bytes) != bytes.size())
        throw std::runtime_error("Could not write the job.");
    return true;
}

void FuzzyDialog::start()
{
    m_cancelled = false;
    m_reportedPath.clear();
    m_pending.clear();
    setBusy(true);
    try {
        QString requestPath;
        if (!prepareJob(requestPath)) { setBusy(false); m_work.reset(); return; }
        QSettings settings;
        settings.setValue("qFuzzyRESF/python", m_python->text().trimmed());
        settings.setValue("qFuzzyRESF/units", m_units->currentIndex());
        settings.setValue("qFuzzyRESF/profile08", m_profile->currentData().toString());
        settings.setValue("qFuzzyRESF/outputDir", QFileInfo(m_output->text()).absolutePath());
        m_progress->setValue(0);
        log(tr("Starting the local engine. Dependencies must be installed in the selected Python environment."));
        m_process.setWorkingDirectory(m_work->path());
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert("PYTHONUTF8", "1");
        environment.insert("OPENBLAS_NUM_THREADS", "2");
        environment.insert("OMP_NUM_THREADS", "2");
        environment.insert("PYTHONUNBUFFERED", "1");
        m_process.setProcessEnvironment(environment);
        m_process.start(m_python->text().trimmed(), {m_work->filePath("run_pipeline.py"), "--request", requestPath});
    } catch (const std::exception& error) {
        log(QString::fromUtf8(error.what()));
        setBusy(false);
        m_work.reset();
    }
}

void FuzzyDialog::readOutput()
{
    m_pending += m_process.readAllStandardOutput();
    while (m_pending.contains('\n')) {
        const auto end = m_pending.indexOf('\n');
        const auto line = m_pending.left(end);
        m_pending.remove(0, end + 1);
        const auto event = QJsonDocument::fromJson(line).object();
        const auto type = event.value("event").toString();
        if (type == "progress") {
            m_progress->setValue(event.value("percent").toInt());
            m_progress->setFormat(event.value("stage").toString() + " · %p%");
        } else if (type == "result") {
            m_reportedPath = event.value("output").toString();
            const auto counts = event.value("counts").toObject();
            log(tr("IFC validated: %1 walls, %2 roof surfaces, %3 provisional spaces.\nReports: %4")
                .arg(counts.value("IfcWall").toInt()).arg(counts.value("IfcRoof").toInt()).arg(counts.value("IfcSpace").toInt())
                .arg(event.value("diagnostics").toString()));
        } else if (event.contains("message")) {
            log(event.value("message").toString());
        } else if (!line.trimmed().isEmpty()) {
            log(QString::fromUtf8(line).left(2048));
        }
    }
    if (m_pending.size() > 1024 * 1024) m_pending.clear();
}

void FuzzyDialog::finished(int code, QProcess::ExitStatus status)
{
    readOutput();
    if (code == 0 && status == QProcess::NormalExit && QFileInfo::exists(m_reportedPath)) {
        m_resultPath = m_reportedPath;
        log(tr("Saved: %1").arg(m_resultPath));
        m_progress->setValue(100);
    } else {
        log(m_cancelled ? tr("Processing cancelled.") : tr("Processing failed (code %1). See the preceding message.").arg(code));
    }
    setBusy(false);
    m_work.reset();
}
