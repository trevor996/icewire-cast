#include "TabletLink.h"
#include "../Config.h"
#include "../obs-websocket.h"
#include "../utils/Crypto.h"
#include "../websocketserver/WebSocketServer.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QNetworkInterface>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QTableWidget>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <qrcodegen.hpp>
#include <algorithm>
#include <functional>

namespace {

bool isPrivateIPv4(const QHostAddress &address)
{
	if (address.protocol() != QAbstractSocket::IPv4Protocol)
		return false;
	return address.isInSubnet(QHostAddress("10.0.0.0"), 8) ||
	       address.isInSubnet(QHostAddress("172.16.0.0"), 12) ||
	       address.isInSubnet(QHostAddress("192.168.0.0"), 16);
}

QPixmap pairingQr(const QString &address)
{
	const QByteArray data = "icewirecast://desktop/connect?address=" + QUrl::toPercentEncoding(address);
	const auto code = qrcodegen::QrCode::encodeText(data.constData(), qrcodegen::QrCode::Ecc::MEDIUM);
	const int size = code.getSize();
	constexpr int pixelScale = 4;
	constexpr int border = 4;
	QPixmap image((size + 2 * border) * pixelScale, (size + 2 * border) * pixelScale);
	image.fill(Qt::white);
	QPainter painter(&image);
	for (int y = 0; y < size; ++y)
		for (int x = 0; x < size; ++x)
			if (code.getModule(x, y))
				painter.fillRect((x + border) * pixelScale, (y + border) * pixelScale,
						 pixelScale, pixelScale, Qt::black);
	return image;
}

class TabletLinkDialog final : public QDialog {
public:
	explicit TabletLinkDialog(QWidget *parent) : QDialog(parent)
	{
		setWindowTitle("ICEWIRE CAST · Link Tablets");
		setMinimumWidth(465);
		setAttribute(Qt::WA_DeleteOnClose);

		auto *layout = new QVBoxLayout(this);
		auto *instructions = new QLabel(
			"Connect each Samsung tablet to the same trusted Wi-Fi or wired network as this desktop. "
			"Open Desktop control in ICEWIRE Cast and scan this QR code. Enter the desktop password shown here. "
			"All connected operators control the same desktop Program.", this);
		instructions->setWordWrap(true);
		instructions->setTextFormat(Qt::PlainText);
		layout->addWidget(instructions);

		auto *form = new QFormLayout;
		networks = new QComboBox(this);
		for (const auto &adapter : QNetworkInterface::allInterfaces()) {
			const auto flags = adapter.flags();
			if (!flags.testFlag(QNetworkInterface::IsUp) ||
			    !flags.testFlag(QNetworkInterface::IsRunning) ||
			    flags.testFlag(QNetworkInterface::IsLoopBack))
				continue;
			for (const auto &entry : adapter.addressEntries()) {
				if (!isPrivateIPv4(entry.ip()) || entry.prefixLength() < 8 || entry.prefixLength() > 30)
					continue;
				const QString ip = entry.ip().toString();
				networks->addItem(QString("%1 · %2").arg(adapter.humanReadableName(), ip), ip);
				networks->setItemData(networks->count() - 1, entry.prefixLength(), Qt::UserRole + 1);
			}
		}
		form->addRow("Desktop network", networks);
		layout->addLayout(form);

		status = new QLabel(this);
		status->setWordWrap(true);
		status->setTextFormat(Qt::PlainText);
		layout->addWidget(status);

		connection = new QGroupBox("Invite a tablet", this);
		auto *connectionLayout = new QVBoxLayout(connection);
		qr = new QLabel(connection);
		qr->setAlignment(Qt::AlignHCenter);
		qr->setAccessibleName("ICEWIRE desktop connection QR code");
		connectionLayout->addWidget(qr);

		auto *credentials = new QFormLayout;
		addressField = new QLineEdit(connection);
		addressField->setReadOnly(true);
		credentials->addRow("Desktop address", addressField);
		password = new QLineEdit(connection);
		password->setReadOnly(true);
		password->setEchoMode(QLineEdit::Password);
		credentials->addRow("Desktop password", password);
		auto *reveal = new QPushButton("Show password", connection);
		reveal->setCheckable(true);
		connect(reveal, &QPushButton::toggled, this, [this, reveal](bool showing) {
			password->setEchoMode(showing ? QLineEdit::Normal : QLineEdit::Password);
			reveal->setText(showing ? "Hide password" : "Show password");
		});
		resetPasswordVisibility = [reveal] { reveal->setChecked(false); };
		credentials->addRow(QString(), reveal);
		connectionLayout->addLayout(credentials);
		layout->addWidget(connection);

		tabletList = new QTableWidget(0, 2, this);
		tabletList->setAccessibleName("Connected operators");
		tabletList->setHorizontalHeaderLabels({"Connected operator address", "Access"});
		tabletList->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
		tabletList->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
		tabletList->verticalHeader()->hide();
		tabletList->setEditTriggers(QAbstractItemView::NoEditTriggers);
		tabletList->setMinimumHeight(110);
		layout->addWidget(tabletList);

		auto *actions = new QDialogButtonBox(QDialogButtonBox::Close, this);
		toggle = actions->addButton("Enable tablet access", QDialogButtonBox::ActionRole);
		connect(actions, &QDialogButtonBox::rejected, this, &QDialog::close);
		connect(toggle, &QPushButton::clicked, this, [this] {
			const auto config = GetConfig();
			if (!config || operationRunning)
				return;
			if (!config->CrewLinkAddress.isEmpty())
				stopCrewLink();
			else
				startCrewLink();
		});
		layout->addWidget(actions);

		auto *timer = new QTimer(this);
		connect(timer, &QTimer::timeout, this, [this] { refreshSessions(); });
		timer->start(1000);
		refresh();
	}

protected:
	void closeEvent(QCloseEvent *event) override
	{
		if (operationRunning)
			event->ignore();
		else
			QDialog::closeEvent(event);
	}

private:
	void refresh()
	{
		const auto config = GetConfig();
		const auto server = GetWebSocketServer();
		if (!config || !server)
			return;
		const bool active = !config->CrewLinkAddress.isEmpty();
		const bool ready = active && !operationRunning && server->IsListening();
		networks->setEnabled(!active && !operationRunning);
		toggle->setText(active ? "End tablet access" : "Enable tablet access");
		toggle->setEnabled(!operationRunning && (active || networks->count() > 0));
		connection->setVisible(ready);
		tabletList->setVisible(ready);
		resetPasswordVisibility();
		password->clear();
		if (ready) {
			const QString address = QString("%1:%2").arg(config->CrewLinkAddress).arg(config->ServerPort.load());
			addressField->setText(address);
			password->setText(QString::fromStdString(config->CrewLinkPassword));
			qr->setPixmap(pairingQr(address));
			status->setText("Tablet access is on. Choose End tablet access to disconnect the crew and change the password.");
		} else if (error.isEmpty()) {
			status->setText(operationRunning ? "Ending tablet access…" : networks->count() ? "Tablet access is off."
							: "Connect this desktop to a private IPv4 network, then reopen Link Tablets.");
		}
		if (!error.isEmpty())
			status->setText(error);
		refreshSessions();
	}

	void refreshSessions()
	{
		const auto config = GetConfig();
		const auto server = GetWebSocketServer();
		if (!config || !server || operationRunning || config->CrewLinkAddress.isEmpty())
			return;
		const auto sessions = server->GetWebSocketSessions();
		std::vector<WebSocketServer::WebSocketSessionState> operators;
		for (const auto &session : sessions)
			if (session.isIdentified)
				operators.push_back(session);

		// Keep the buttons stable while the crew list has not changed.
		const auto sameConnection = [](const auto &left, const auto &right) {
			return !left.hdl.owner_before(right.hdl) && !right.hdl.owner_before(left.hdl);
		};
		if (operators.size() == visibleSessions.size() &&
		    std::equal(operators.begin(), operators.end(), visibleSessions.begin(), sameConnection))
			return;
		visibleSessions = std::move(operators);
		tabletList->setRowCount(0);
		for (const auto &session : visibleSessions) {
			const int row = tabletList->rowCount();
			tabletList->insertRow(row);
			tabletList->setItem(row, 0, new QTableWidgetItem(QString::fromStdString(session.remoteAddress)));
			auto *remove = new QPushButton("Disconnect", tabletList);
			remove->setToolTip("Close this connection. It may reconnect until tablet access ends.");
			tabletList->setCellWidget(row, 1, remove);
			connect(remove, &QPushButton::clicked, this, [server, handle = session.hdl] {
				server->InvalidateSession(handle);
			});
		}
	}

	void startCrewLink()
	{
		const auto config = GetConfig();
		const auto server = GetWebSocketServer();
		if (!config || !server || networks->currentIndex() < 0)
			return;
		if (server->IsListening()) {
			QMessageBox::information(this, "Tablet access unavailable",
						 "An existing WebSocket server is already running. Disable it before "
						 "starting a secure session for the tablet crew.");
			return;
		}

		config->CrewLinkAddress = networks->currentData().toString();
		config->CrewLinkPrefix = networks->currentData(Qt::UserRole + 1).toInt();
		config->CrewLinkPassword = Utils::Crypto::GeneratePassword(16);
		error.clear();
		server->Start();
		if (!server->IsListening()) {
			clearLink(*config);
			error = "ICEWIRE could not start tablet access. Check the selected network and the desktop port.";
		}
		refresh();
	}

	void stopCrewLink()
	{
		const auto server = GetWebSocketServer();
		const auto config = GetConfig();
		if (!config || !server)
			return;
		operationRunning = true;
		refresh();
		// Existing obs-websocket requests can wait for the main UI thread. Allow
		// them to finish before the background shutdown joins the worker pool.
		auto *shutdown = QThread::create([server] { server->Stop(); });
		connect(shutdown, &QThread::finished, this, [this, config] {
			clearLink(*config);
			operationRunning = false;
			visibleSessions.clear();
			tabletList->setRowCount(0);
			refresh();
		});
		connect(shutdown, &QThread::finished, shutdown, &QObject::deleteLater);
		shutdown->start();
	}

	void clearLink(Config &config)
	{
		config.CrewLinkAddress.clear();
		config.CrewLinkPrefix = -1;
		config.CrewLinkPassword.clear();
	}

	QComboBox *networks;
	QLabel *status;
	QGroupBox *connection;
	QLabel *qr;
	QLineEdit *addressField;
	QLineEdit *password;
	QTableWidget *tabletList;
	QPushButton *toggle;
	QString error;
	std::function<void()> resetPasswordVisibility;
	std::vector<WebSocketServer::WebSocketSessionState> visibleSessions;
	bool operationRunning = false;
};

QPointer<TabletLinkDialog> tabletLinkDialog;

} // namespace

void ShowIwcTabletLink(QWidget *parent)
{
	if (!tabletLinkDialog)
		tabletLinkDialog = new TabletLinkDialog(parent);
	tabletLinkDialog->show();
	tabletLinkDialog->raise();
	tabletLinkDialog->activateWindow();
}

void CloseIwcTabletLink()
{
	delete tabletLinkDialog.data();
}
