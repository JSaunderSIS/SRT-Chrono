#pragma once
#include <functional>
#include <string>
#include <vector>
#include "Menu.h"
#include "Ui.h"

struct MenuItem {
        enum class Style : uint8_t { Normal, Danger };

        std::string                       label;

        // Action when an item is selected. nullptr - just close the menu.
        // The action can open other menus: m.open(...), m.close(), m.closeAll().
        std::function<void(MenuManager&)> action;

        Style                             style = Style::Normal;
};

// Generic "title [+ message] + row of buttons" menu.
// Encoder - selection, press - confirm, USER - cancel.
class ListMenu : public Menu {
    public:
        ListMenu(std::string title, std::vector<MenuItem> items, std::string message = "", size_t initialSelection = 0);

        void onRotate(int direction, uint32_t now) override;
        void onSelect(uint32_t now) override;
        void draw(Ui& ui) override;

    private:
        std::string               title_;
        std::string               message_;
        std::vector<MenuItem>     items_;
        std::vector<DialogButton> buttons_;
        size_t                    selected_ = 0;
};

// One row of PickerMenu.
struct PickItem {
        std::string                       label;
        std::string                       value;          // right-aligned, optional
        std::function<void(MenuManager&)> action;         // nullptr - just close the menu
        bool                              marked = false; // highlighted (current choice, best lap...)
};

// Vertical scrollable list (many items). Encoder - selection, press - confirm, USER - cancel.
class PickerMenu : public Menu {
    public:
        PickerMenu(std::string title, std::vector<PickItem> items, size_t initialSelection = 0);

        void onRotate(int direction, uint32_t now) override;
        void onSelect(uint32_t now) override;
        void draw(Ui& ui) override;

    private:
        std::string           title_;
        std::vector<PickItem> items_;
        std::vector<ListRow>  rows_;
        size_t                selected_ = 0;
};

// ---- Ready-made menus ----

// Confirmation dialog. "NO" is selected by default.
std::shared_ptr<Menu> makeConfirmMenu(std::string title, std::string message, std::function<void()> onYes);

// Power menu: SLEEP / POWER OFF. onShutdown(powerOff) - does not return control.
std::shared_ptr<Menu> makePowerMenu(std::function<void(bool powerOff)> onShutdown);
