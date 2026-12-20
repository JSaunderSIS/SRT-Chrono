#include "Menus.h"

// ------------------------------------------------------------ ListMenu

ListMenu::ListMenu(std::string title, std::vector<MenuItem> items, std::string message, size_t initialSelection)
    : title_(std::move(title)), message_(std::move(message)), items_(std::move(items)), selected_(initialSelection) {
    if (selected_ >= items_.size()) selected_ = 0;
}

void ListMenu::onRotate(int direction, uint32_t) {
    if (items_.empty()) return;
    if (direction > 0 && selected_ + 1 < items_.size()) ++selected_;
    if (direction < 0 && selected_ > 0) --selected_;
}

void ListMenu::onSelect(uint32_t) {
    if (items_.empty()) {
        close();
        return;
    }

    const auto& action = items_[selected_].action;
    if (action)
        action(manager());
    else
        close();
}

void ListMenu::draw(Ui& ui) {
    buttons_.clear();
    for (const auto& item : items_) {
        buttons_.push_back(DialogButton{item.label.c_str(), item.style == MenuItem::Style::Danger});
    }

    DialogView view;
    view.title       = title_.c_str();
    view.message     = message_.c_str();
    view.buttons     = buttons_.data();
    view.buttonCount = buttons_.size();
    view.selected    = selected_;
    ui.drawDialog(view);
}

// ------------------------------------------------------------ PickerMenu

PickerMenu::PickerMenu(std::string title, std::vector<PickItem> items, size_t initialSelection)
    : title_(std::move(title)), items_(std::move(items)), selected_(initialSelection) {
    if (selected_ >= items_.size()) selected_ = 0;
}

void PickerMenu::onRotate(int direction, uint32_t) {
    if (items_.empty()) return;
    if (direction > 0 && selected_ + 1 < items_.size()) ++selected_;
    if (direction < 0 && selected_ > 0) --selected_;
}

void PickerMenu::onSelect(uint32_t) {
    if (items_.empty()) {
        close();
        return;
    }

    const auto& action = items_[selected_].action;
    if (action)
        action(manager());
    else
        close();
}

void PickerMenu::draw(Ui& ui) {
    rows_.clear();
    for (const auto& item : items_) rows_.push_back(ListRow{item.label.c_str(), item.value.c_str(), item.marked});

    ListView view;
    view.title    = title_.c_str();
    view.rows     = rows_.data();
    view.count    = rows_.size();
    view.selected = selected_;
    ui.drawList(view);
}

// ------------------------------------------------------------ Factories

std::shared_ptr<Menu> makeConfirmMenu(std::string title, std::string message, std::function<void()> onYes) {
    std::vector<MenuItem> items;
    items.push_back({"NO", nullptr, MenuItem::Style::Normal});
    items.push_back({"YES",
                     [onYes](MenuManager& m) {
                         m.close();
                         if (onYes) onYes();
                     },
                     MenuItem::Style::Danger});

    return std::make_shared<ListMenu>(std::move(title), std::move(items), std::move(message), 0);
}

std::shared_ptr<Menu> makePowerMenu(std::function<void(bool powerOff)> onShutdown) {
    std::vector<MenuItem> items;

    items.push_back({"SLEEP", [onShutdown](MenuManager&) { onShutdown(false); }, MenuItem::Style::Normal});

    items.push_back({"POWER OFF",
                     [onShutdown](MenuManager& m) {
                         if (cfg::CONFIRM_POWER_OFF) {
                             m.open(makeConfirmMenu("POWER OFF", "Are you sure?", [onShutdown] { onShutdown(true); }));
                         } else {
                             onShutdown(true);
                         }
                     },
                     MenuItem::Style::Danger});

    return std::make_shared<ListMenu>("POWER MENU", std::move(items), "", 0);
}
