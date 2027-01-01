import AppKit
import UniformTypeIdentifiers

/// 「顯示每個按鍵的 App」清單:圖示+名稱,下方有加入與移除。
final class AppListView: NSStackView, NSTableViewDataSource, NSTableViewDelegate, NSMenuDelegate {
    private unowned let app: AppController
    private let table = NSTableView()
    private let addButton = NSPopUpButton(frame: .zero, pullsDown: true)
    private let removeButton = NSButton(title: "－ 移除", target: nil, action: nil)

    init(app: AppController) {
        self.app = app
        super.init(frame: .zero)
        orientation = .vertical
        alignment = .leading
        spacing = 8

        table.addTableColumn(NSTableColumn(identifier: .init("app")))
        table.headerView = nil
        table.rowHeight = 28
        table.style = .plain
        table.dataSource = self
        table.delegate = self
        table.allowsEmptySelection = true
        table.setAccessibilityLabel("顯示每個按鍵的 App")
        let scroll = NSScrollView()
        scroll.documentView = table
        scroll.hasVerticalScroller = true
        scroll.autohidesScrollers = true
        scroll.borderType = .bezelBorder
        scroll.widthAnchor.constraint(equalToConstant: 320).isActive = true
        scroll.heightAnchor.constraint(equalToConstant: 100).isActive = true

        addButton.addItem(withTitle: "＋ 加入 App…")
        addButton.menu?.delegate = self
        removeButton.target = self
        removeButton.action = #selector(removeSelected)
        addArrangedSubview(scroll)
        addArrangedSubview(NSStackView(views: [addButton, removeButton]))
        reload()
    }
    required init?(coder: NSCoder) { fatalError("不使用 nib") }

    var rows: [String] { app.store.value.allKeysApps }

    func reload(selecting entry: String? = nil) {
        table.reloadData()
        table.sizeLastColumnToFit()
        if let entry, let i = rows.firstIndex(of: entry) {
            table.selectRowIndexes([i], byExtendingSelection: false)
            table.scrollRowToVisible(i)
        }
        removeButton.isEnabled = table.selectedRow >= 0
    }

    func add(_ id: String) {
        app.addAllKeysApp(id)
        reload(selecting: AppRule.match(id, in: rows))
    }

    func select(row: Int) { table.selectRowIndexes([row], byExtendingSelection: false) }

    @objc func removeSelected() {
        guard rows.indices.contains(table.selectedRow) else { return }
        app.removeAllKeysApp(rows[table.selectedRow])
        table.deselectAll(nil)
        reload()
    }

    // MARK: 清單

    func numberOfRows(in tableView: NSTableView) -> Int { rows.count }

    func tableView(_ tableView: NSTableView, viewFor column: NSTableColumn?, row: Int) -> NSView? {
        let info = AppController.appInfo(rows[row])
        let icon = NSImageView(image: info.icon)
        icon.widthAnchor.constraint(equalToConstant: 20).isActive = true
        icon.heightAnchor.constraint(equalToConstant: 20).isActive = true
        let name = NSTextField(labelWithString: info.name)
        name.lineBreakMode = .byTruncatingTail
        let line = NSStackView(views: [icon, name])
        if !info.installed {
            let missing = NSTextField(labelWithString: "這台 Mac 沒找到")
            missing.font = .systemFont(ofSize: 11)
            missing.textColor = .secondaryLabelColor
            line.addArrangedSubview(missing)
        }
        line.edgeInsets = NSEdgeInsets(top: 0, left: 6, bottom: 0, right: 6)
        return line
    }

    func tableViewSelectionDidChange(_ notification: Notification) { removeButton.isEnabled = table.selectedRow >= 0 }

    // MARK: 加入

    /// 每次打開才讀取目前開著的 App
    func menuNeedsUpdate(_ menu: NSMenu) {
        while menu.items.count > 1 { menu.removeItem(at: 1) } // 第一項是按鈕標題
        var seen = Set<String>()
        let running = NSWorkspace.shared.runningApplications
            .filter { $0.activationPolicy == .regular && $0 != .current }
            .compactMap { r -> (String, NSImage?, String)? in
                guard let id = AppController.ruleID(of: r), AppRule.match(id, in: rows) == nil, seen.insert(AppRule.entry(for: id)).inserted else { return nil }
                return (AppRule.groupName(AppRule.entry(for: id)) ?? r.localizedName ?? id, r.icon, id)
            }
            .sorted { $0.0.localizedStandardCompare($1.0) == .orderedAscending }
        menu.addItem(.sectionHeader(title: running.isEmpty ? "目前開著的 App 都已加入" : "目前開著的 App"))
        for (name, icon, id) in running {
            let item = ActionMenuItem(name) { [weak self] in self?.add(id) }
            let small = icon?.copy() as? NSImage
            small?.size = NSSize(width: 16, height: 16)
            item.image = small
            menu.addItem(item)
        }
        menu.addItem(.separator())
        menu.addItem(ActionMenuItem("從「應用程式」資料夾選擇…") { [weak self] in self?.choose() })
    }

    private func choose() {
        guard let window else { return }
        let p = NSOpenPanel()
        p.directoryURL = URL(fileURLWithPath: "/Applications")
        p.allowedContentTypes = [.application]
        p.allowsMultipleSelection = true
        p.message = "選擇要顯示每個按鍵的 App"
        p.prompt = "加入"
        p.beginSheetModal(for: window) { [weak self] r in
            guard r == .OK else { return }
            for url in p.urls { self?.add(AppRule.identify(bundleID: Bundle(url: url)?.bundleIdentifier, path: url.path) ?? "") }
        }
    }
}
