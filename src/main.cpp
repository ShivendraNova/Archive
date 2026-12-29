#include <QtWidgets>
#include <QProcess>
int main(int argc,char **argv){
 QApplication app(argc,argv);
 app.setApplicationName("Archive");
 app.setStyle("Fusion");
 QWidget window; window.setWindowTitle("Archive | Compression Studio"); window.resize(1000,650);
 window.setStyleSheet("QWidget{background:#141720;color:#e8eaf2;font-size:14px;} QPushButton{background:#30364a;border:0;border-radius:8px;padding:12px 20px;} QPushButton:hover{background:#6258d9;} QPushButton:disabled{color:#777;} QPlainTextEdit,QLineEdit{background:#1e2330;border:1px solid #343b50;border-radius:8px;padding:10px;} QLabel#heading{font-size:30px;font-weight:700;}");
 auto *layout=new QVBoxLayout(&window); layout->setContentsMargins(24,24,24,24);
 auto *heading=new QLabel("Archive"); heading->setObjectName("heading"); layout->addWidget(heading);
 layout->addWidget(new QLabel("COMPRESSION STUDIO  /  Windows"));
 auto *path=new QLineEdit; path->setPlaceholderText("Select an archive"); path->setReadOnly(true); layout->addWidget(path);
 auto *bar=new QHBoxLayout; layout->addLayout(bar);
 auto *log=new QPlainTextEdit; log->setReadOnly(true); log->setPlaceholderText("Archive contents and operation output"); layout->addWidget(log,1);
 auto *status=new QLabel("Ready"); layout->addWidget(status);
 auto *proc=new QProcess(&window); proc->setProcessChannelMode(QProcess::MergedChannels);
 QList<QPushButton*> buttons;
 auto run=[&](QStringList args){if(proc->state()!=QProcess::NotRunning)return; log->clear();status->setText("Working…");for(auto *b:buttons)b->setEnabled(false);proc->start(QCoreApplication::applicationDirPath()+"/archive-engine.exe",args);};
 QObject::connect(proc,&QProcess::readyReadStandardOutput,[&]{log->moveCursor(QTextCursor::End);log->insertPlainText(QString::fromLocal8Bit(proc->readAllStandardOutput()));});
 QObject::connect(proc,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),[&](int code,QProcess::ExitStatus s){status->setText(code==0&&s==QProcess::NormalExit?"Completed":QString("Operation failed or warned: %1").arg(code));for(auto *b:buttons)b->setEnabled(true);});
 QObject::connect(proc,&QProcess::errorOccurred,[&](QProcess::ProcessError){status->setText(proc->errorString());for(auto *b:buttons)b->setEnabled(true);});
 auto add=[&](QString title,auto fn){auto *b=new QPushButton(title);buttons<<b;bar->addWidget(b);QObject::connect(b,&QPushButton::clicked,fn);};
 add("Open",[&]{auto p=QFileDialog::getOpenFileName(&window,"Open archive");if(!p.isEmpty()){path->setText(p);run({"l","--",p});}});
 add("Create",[&]{auto inputs=QFileDialog::getOpenFileNames(&window,"Select files");if(inputs.isEmpty())return;auto out=QFileDialog::getSaveFileName(&window,"Create archive",QString(),"7-Zip (*.7z);;ZIP (*.zip);;TAR (*.tar)");if(out.isEmpty())return;path->setText(out);QStringList a={"a","--",out};a.append(inputs);run(a);});
 add("Extract",[&]{if(path->text().isEmpty())return;auto out=QFileDialog::getExistingDirectory(&window,"Extract to an empty folder");if(out.isEmpty())return;if(!QDir(out).entryList(QDir::AllEntries|QDir::Hidden|QDir::System|QDir::NoDotAndDotDot).isEmpty()){QMessageBox::warning(&window,"Archive","Choose an empty folder.");return;}run({"x","-aos","-o"+out,"--",path->text()});});
 add("Test",[&]{if(!path->text().isEmpty())run({"t","--",path->text()});});
 auto *cancel=new QPushButton("Cancel");bar->addWidget(cancel);QObject::connect(cancel,&QPushButton::clicked,[&]{if(proc->state()!=QProcess::NotRunning)proc->kill();});
 window.show();return app.exec();
}
