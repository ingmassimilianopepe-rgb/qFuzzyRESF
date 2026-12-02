// SPDX-License-Identifier: GPL-3.0-or-later
// Actual plugin and Qt -> XYZ64 -> QProcess -> Python -> IFC integration test.
#include "FuzzyDialog.h"
#include <ccPointCloud.h>
#include <ccStdPluginInterface.h>
#include <QApplication>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPluginLoader>
#include <QPushButton>
#include <QSet>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
void require(bool ok, const QString& message) {
    if (!ok) throw std::runtime_error(message.toUtf8().constData());
}
QByteArray readBytes(const QString& path) {
    QFile f(path); require(f.open(QIODevice::ReadOnly), "Cannot read " + path + ": " + f.errorString());
    return f.readAll();
}
QJsonObject readObject(const QString& path) {
    QJsonParseError e; const auto d = QJsonDocument::fromJson(readBytes(path), &e);
    require(e.error == QJsonParseError::NoError && d.isObject(), "Invalid JSON " + path + ": " + e.errorString());
    return d.object();
}
void report(const QString& stage, const QString& message) {
    const auto b = QJsonDocument(QJsonObject{{"stage",stage},{"message",message}}).toJson(QJsonDocument::Compact);
    std::cout.write(b.constData(), b.size()); std::cout << std::endl;
}
void checkProfiles(FuzzyDialog& dialog) {
    require(!dialog.findChild<QComboBox*>("reconstructionMode"), "Unexpected separate interior/exterior selector");
    auto* p = dialog.findChild<QComboBox*>("reconstructionProfile");
    require(p, "Missing reconstructionProfile widget");
    const QSet<QString> expected{"monotone","evidence","relational","geometry_only",
        "experimental_local_continuous","experimental_local_fuzzy","experimental_catalogue_crisp",
        "experimental_catalogue_continuous","experimental_catalogue_fuzzy"};
    QSet<QString> actual;
    for (int i=0;i<p->count();++i) actual.insert(p->itemData(i).toString());
    require(actual == expected && p->count() == expected.size(),
            QString("Profile contract mismatch: expected %1 unique IDs, got %2 entries / %3 IDs")
                .arg(expected.size()).arg(p->count()).arg(actual.size()));
    const auto remembered = QSettings().value("qFuzzyRESF/profile08", "experimental_catalogue_continuous").toString();
    require(p->currentData().toString() == remembered, "Dialog did not restore the selected profile or method 0.8 default");
    require(dialog.windowTitle().contains("0.8.0"), "Dialog does not identify tool 0.8.0");
}
QJsonObject runBridge(ccPointCloud* cloud, const QString& profileId, int units,
                      const QString& python, const QString& output) {
    report(profileId, "Starting real Qt/Python bridge");
    FuzzyDialog dialog(cloud,nullptr); checkProfiles(dialog);
    auto* py=dialog.findChild<QLineEdit*>("pythonPath");
    auto* out=dialog.findChild<QLineEdit*>("outputPath");
    auto* unit=dialog.findChild<QComboBox*>("sourceUnits");
    auto* profile=dialog.findChild<QComboBox*>("reconstructionProfile");
    auto* catalogue=dialog.findChild<QLineEdit*>("cataloguePath");
    auto* start=dialog.findChild<QPushButton*>("generateIfc");
    auto* log=dialog.findChild<QPlainTextEdit*>();
    require(py && out && unit && profile && catalogue && start && log, "Missing bridge dialog widget");
    py->setText(python); out->setText(output); unit->setCurrentIndex(units);
    const int chosen=profile->findData(profileId); require(chosen >= 0,"Missing profile " + profileId);
    profile->setCurrentIndex(chosen); catalogue->clear(); // Exercise bundled qrc catalogue.
    QEventLoop loop; QTimer poll,watchdog; bool started=false,timedOut=false;
    QObject::connect(&poll,&QTimer::timeout,&loop,[&] {if(started && start->isEnabled()) loop.quit();});
    QObject::connect(&watchdog,&QTimer::timeout,&loop,[&] {timedOut=true;loop.quit();});
    poll.start(100); watchdog.setSingleShot(true); watchdog.start(180000);
    QTimer::singleShot(0,&loop,[&] {start->click();started=true;});
    dialog.show(); loop.exec(); poll.stop(); watchdog.stop();
    const QString logs=log->toPlainText(); QFile lf(output + ".native.log");
    require(lf.open(QIODevice::WriteOnly),"Cannot save native dialog log"); lf.write(logs.toUtf8()); lf.close();
    require(!timedOut,profileId + ": native bridge timed out\n" + logs);
    require(QFileInfo::exists(output) && QFileInfo(dialog.resultPath()).canonicalFilePath() == QFileInfo(output).canonicalFilePath(),
            profileId + ": IFC was not published successfully\n" + logs);
    const QFileInfo info(output);
    const QString folder=info.dir().filePath(info.completeBaseName() + ".fuzzyresf");
    const auto summary=readObject(folder + "/summary.json");
    require(summary.value("tool_version").toString() == "0.8.0","Wrong embedded backend tool version");
    require(summary.value("profile").toString() == profileId,"Backend used a different profile");
    require(summary.value("mode").toString() == "unified","Backend did not use unified mode");
    require(summary.value("reference_used").isBool() && !summary.value("reference_used").toBool(),"Reference independence flag missing or wrong");
    const auto sha=QString::fromLatin1(QCryptographicHash::hash(readBytes(output),QCryptographicHash::Sha256).toHex());
    require(summary.value("ifc_sha256").toString() == sha,"Published IFC does not match recorded hash");
    report(profileId,"Published IFC and matching summary verified");
    return {{"profile",profileId},{"output",output},{"diagnostics",folder},{"summary",summary},{"passed",true}};
}
void checkRooms(const QJsonObject& job) {
    const auto counts=job.value("summary").toObject().value("counts").toObject();
    require(counts.value("IfcWall").toInt() == 5 && counts.value("IfcSpace").toInt() == 2,"Synthetic two-room structure is wrong");
    const auto low=readObject(job.value("diagnostics").toString() + "/audit.json").value("actual_min_m").toArray();
    require(low.size()==3 && std::abs(low[0].toDouble()-500000.)<=.01 && std::abs(low[1].toDouble()-4200000.)<=.01 && std::abs(low[2].toDouble()-100.)<=.01,
            "Global shift / scale / millimetre conversion mismatch");
}
}
int main(int argc,char** argv) {
    QApplication app(argc,argv); app.setOrganizationName("qFuzzyRESF-test"); app.setApplicationName("native-smoke");
    try {
        require(argc==3 || argc==4,"Usage: qFuzzyRESF_smoke plugin-library python [evidence-directory]");
        QTemporaryDir temporary; require(temporary.isValid(),"Cannot create temporary directory");
        const QString root=argc==4 ? QString::fromLocal8Bit(argv[3]) : temporary.path();
        require(QDir().mkpath(root),"Cannot create evidence directory " + root);
        // Isolate settings from the user's registry/configuration. Later jobs
        // still exercise the production dialog's remembered-profile behavior.
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,QDir(root).filePath("settings"));
        const auto output=[&](const QString& name){return QDir(root).filePath(name);};
        const QString python=QString::fromLocal8Bit(argv[2]);
        QPluginLoader loader(QString::fromLocal8Bit(argv[1]));
        auto* plugin=qobject_cast<ccStdPluginInterface*>(loader.instance());
        require(plugin,"Cannot load actual plugin: " + loader.errorString());
        const auto actions=plugin->getActions();
        require(actions.size()==1 && !actions.front()->isEnabled(),"Plugin action contract failed before selection");
        ccPointCloud cloud("Two rooms - native test"); require(cloud.reserve(140000),"Cannot reserve room fixture");
        for(int x=0;x<=200;++x) for(int y=0;y<=125;++y) for(const float z:{0.f,3.f}) cloud.addPoint(CCVector3(x*.04f,y*.04f,z));
        for(const float x:{0.f,4.f,8.f}) for(int y=0;y<=125;++y) for(int z=0;z<=75;++z) cloud.addPoint(CCVector3(x,y*.04f,z*.04f));
        for(const float y:{0.f,5.f}) for(int x=0;x<=200;++x) for(int z=0;z<=75;++z) cloud.addPoint(CCVector3(x*.04f,y,z*.04f));
        cloud.setGlobalShift(CCVector3d(-500000000.,-4200000000.,-100000.)); cloud.setGlobalScale(.001);
        plugin->onNewSelection({&cloud}); require(actions.front()->isEnabled(),"Single cloud did not enable action");
        plugin->onNewSelection({&cloud,&cloud}); require(!actions.front()->isEnabled(),"Multiple selection did not disable action");
        QJsonArray jobs;
        for(const auto& item:{qMakePair(QString("geometry_only"),QString::fromUtf8("BIM città geometry.ifc")),
                             qMakePair(QString("relational"),QString::fromUtf8("BIM città relational.ifc")),
                             qMakePair(QString("experimental_catalogue_continuous"),QString::fromUtf8("BIM città catalogue.ifc"))}) {
            const auto job=runBridge(&cloud,item.first,2,python,output(item.second)); checkRooms(job);
            if(item.first.startsWith("experimental_catalogue_")) {
                const auto summary=job.value("summary").toObject();
                require(summary.value("method_version").toString().startsWith("0.8"),"Catalogue bridge did not execute method 0.8");
                require(summary.value("profile_calibration").toString()=="EXPERT_UNCALIBRATED","Catalogue expert calibration status lost");
                const auto folder=job.value("diagnostics").toString();
                const auto frozen=readBytes(folder + "/catalogue_source.json");
                require(frozen==readBytes(":/CC/plugin/qFuzzyRESF/backend/fuzzyresf/catalogue_default.json"),"Catalogue bridge did not use bundled qrc JSON");
                const auto hash=QString::fromLatin1(QCryptographicHash::hash(frozen,QCryptographicHash::Sha256).toHex());
                require(summary.value("catalogue_source").toObject().value("sha256").toString()==hash,"Catalogue provenance hash mismatch");
                require(readObject(folder + "/catalogue_snapshot.json").value("catalogue_id").toString()=="MetricHandbook1999_examples","Bundled catalogue identity mismatch");
            }
            jobs.append(job);
        }
        ccPointCloud shell("Sloped roof shell"); require(shell.reserve(150000),"Cannot reserve shell fixture");
        for(int x=0;x<=160;++x) for(int y=0;y<=100;++y) {const float xx=x*.05f; shell.addPoint(CCVector3(xx,y*.05f,3.f+.375f*(4.f-std::abs(xx-4.f))));}
        for(const float y:{0.f,5.f}) for(int x=0;x<=160;++x) for(int z=0;z<=90;++z) {const float xx=x*.05f,zz=z*.05f; if(zz<=3.f+.375f*(4.f-std::abs(xx-4.f))) shell.addPoint(CCVector3(xx,y,zz));}
        for(const float x:{0.f,8.f}) for(int y=0;y<=100;++y) for(int z=0;z<=60;++z) shell.addPoint(CCVector3(x,y*.05f,z*.05f));
        const auto shellJob=runBridge(&shell,"evidence",0,python,output("Shell.ifc"));
        const auto counts=shellJob.value("summary").toObject().value("counts").toObject();
        require(counts.value("IfcSpace").toInt()==0 && counts.value("IfcRoof").toInt()>=1 && counts.value("IfcWall").toInt()>=4,"Shell must have walls and sloped roof without unsupported rooms");
        jobs.append(shellJob);
        QFile rf(output("native_report.json")); const auto bytes=QJsonDocument(QJsonObject{{"passed",true},{"jobs",jobs}}).toJson();
        require(rf.open(QIODevice::WriteOnly) && rf.write(bytes)==bytes.size(),"Cannot save native_report.json");
        report("complete","Actual geometry, relational, method 0.8 catalogue and shell bridges passed"); return 0;
    } catch(const std::exception& e) {std::cerr << "Native bridge failure: " << e.what() << std::endl; report("failure",QString::fromUtf8(e.what())); return 1;}
}
