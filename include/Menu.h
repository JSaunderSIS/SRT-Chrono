#pragma once
#include <memory>
#include <vector>
#include "Config.h"

class Ui;
class MenuManager;

// Base class for a menu screen
class Menu {
    public:
        virtual ~Menu() = default;

        virtual void onOpen(uint32_t now) {}
        virtual void onRotate(int direction, uint32_t now) {} // +-1 per single encoder click
        virtual void onSelect(uint32_t now) {}                // encoder press
        virtual void onBack(uint32_t now) { close(); }        // short press of USER
        virtual void draw(Ui& ui) = 0;

        // Inactivity timeout after which ALL menus close. 0 - no timeout.
        virtual uint32_t timeoutMs() const { return cfg::MENU_TIMEOUT_MS; }

    protected:
        MenuManager& manager() { return *manager_; }
        void close(); // close this menu (will execute after the current event is handled)

    private:
        friend class MenuManager;
        MenuManager* manager_ = nullptr;
};

// Menu stack: a menu opened on top of another (e.g., confirmation on top of the power menu).
// open/close operations are deferred until the end of event handling, so it's safe to call them from the menu's own
// handlers.
class MenuManager {
    public:
        using MenuPtr = std::shared_ptr<Menu>;

        bool isOpen() const { return !stack_.empty(); }

        void open(MenuPtr menu); // push on top of the current one
        void close();            // close the top one
        void closeAll();

        // Input. transitions - raw encoder transitions (signed).
        void rotate(int32_t transitions, uint32_t now);
        void select(uint32_t now);
        void back(uint32_t now);

        void update(uint32_t now); // applies deferred operations, monitors the timeout
        void draw(Ui& ui);

    private:
        enum class OpType : uint8_t { Push, Pop, PopAll };

        struct Op {
                OpType  type;
                MenuPtr menu;
        };

        void applyPending(uint32_t now);

        std::vector<MenuPtr> stack_;
        std::vector<Op>      pending_;
        int32_t              acc_          = 0;
        uint32_t             lastActivity_ = 0;
};
