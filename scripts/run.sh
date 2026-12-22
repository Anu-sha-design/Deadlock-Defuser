#!/bin/bash
# =====================================================================
#  Deadlock Defuser - launcher script
#  Shows: reading user input, variables, environment variables,
#         conditional execution and exit-status checks in the shell.
#  Usage:  bash scripts/run.sh
# =====================================================================

cd "$(dirname "$0")/.." || exit 1

GREEN="\e[32m"; YELLOW="\e[33m"; RED="\e[31m"; CYAN="\e[36m"; RESET="\e[0m"

echo -e "${CYAN}=============================================${RESET}"
echo -e "${CYAN}   DEADLOCK DEFUSER : The Resource Tycoon     ${RESET}"
echo -e "${CYAN}=============================================${RESET}"

# ---------- 1. check the ncurses library ----------
if [ ! -f /usr/include/ncurses.h ]; then
    echo -e "${RED}ncurses is not installed.${RESET}"
    echo "Install it with:  sudo apt install libncurses-dev"
    exit 1
fi

# ---------- 2. which version? ----------
echo "Which version do you want?   1) Terminal   2) Window (Qt GUI)"
read -r -p "Choose [1-2] (default 1): " VERSION
if [ "$VERSION" = "2" ]; then
    if ! pkg-config --exists Qt6Widgets; then
        echo -e "${RED}Qt6 is not installed.${RESET} Install it with:  sudo apt install qt6-base-dev"
        exit 1
    fi
    TARGET=gui
    BINARY=./deadlock_defuser_gui
else
    TARGET=all
    BINARY=./deadlock_defuser
fi

# ---------- 3. build (only if needed) ----------
if [ ! -x "$BINARY" ] || [ -n "$(find src include gui -newer "$BINARY" 2>/dev/null)" ]; then
    echo -e "${YELLOW}Building the project...${RESET}"
    if make $TARGET; then
        echo -e "${GREEN}Build successful.${RESET}"
    else
        echo -e "${RED}Build failed. Fix the errors above.${RESET}"
        exit 1
    fi
fi

# ---------- 4. ask the user ----------
read -r -p "Administrator name: " NAME
NAME=${NAME:-Admin}

echo "Simulation speed:  1) Slow   2) Normal   3) Fast"
read -r -p "Choose [1-3] (default 2): " CHOICE
case "$CHOICE" in
    1) SPEED=0.7 ;;
    3) SPEED=1.5 ;;
    *) SPEED=1.0 ;;
esac

read -r -p "Run the algorithm unit tests first? (y/n): " RUNTESTS
if [ "$RUNTESTS" = "y" ] || [ "$RUNTESTS" = "Y" ]; then
    if make test; then
        echo -e "${GREEN}All algorithm tests passed.${RESET}"
    else
        echo -e "${RED}Some tests failed!${RESET}"
    fi
    read -r -p "Press Enter to start the simulator..."
fi

# ---------- 5. terminal size check (terminal version only) ----------
COLS_NOW=$(tput cols)
LINES_NOW=$(tput lines)
if [ "$TARGET" = "all" ] && { [ "$COLS_NOW" -lt 100 ] || [ "$LINES_NOW" -lt 34 ]; }; then
    echo -e "${YELLOW}Your terminal is ${COLS_NOW}x${LINES_NOW}. Please make it at least 100x34 (maximise the window).${RESET}"
    read -r -p "Press Enter when ready..."
fi

# ---------- 6. pass settings through environment variables ----------
export DD_PLAYER="$NAME"
export DD_SPEED="$SPEED"

$BINARY
STATUS=$?

if [ $STATUS -eq 0 ]; then
    echo -e "${GREEN}Goodbye, $NAME! The system shut down cleanly.${RESET}"
else
    echo -e "${RED}The simulator exited with status $STATUS.${RESET}"
fi
exit $STATUS
