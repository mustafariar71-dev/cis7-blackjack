# Casino Blackjack

**Author** Ahmad Riar  
**Date published** December 16, 2026

## Project description

This CIS7 Discrete Structures project is a C++ blackjack game for one to four players. It uses one 52-card deck and supports hitting, standing, doubling down, and splitting pairs. Players bet practice chips and play against the dealer.

## Programming approach

The program counts unseen cards by blackjack value. It uses conditional probability and recursion to evaluate possible dealer hands, including the hidden card. Each possible draw is weighted by how many copies of that value are left. The game shows the chance of winning by standing or by hitting once and then standing. It recalculates the odds after every hit.

## How to run

From the repository folder, use a C++17 compiler. On Windows with g++ installed, run these commands in PowerShell:

```powershell
g++ -std=c++17 -O2 src/blackjack.cpp -o blackjack.exe
.\blackjack.exe
```

Choose the number of players and enter a bet. Type `H` to hit, `S` to stand, `D` to double, or `P` to split when offered. Type `Q` at a bet prompt to quit.
