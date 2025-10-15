/**
 * @file board_available.cpp
 * @brief 4x4 Sliding Puzzle Available Moves Finder
 * 
* This program analyzes a 4x4 sliding puzzle board configuration and determines
 * all valid moves that can be made from the current state.
 */
#include <iostream>
#include <string>

using namespace std;

/**
 * @brief Finds and displays all available moves for the current board state
 *
 */
void listAvailable(const string &board){
  // TODO: Complete the code
  
}
/**
 * @brief Main function - program entry point
 * 
 * Reads the board configuration from standard input and displays all
 * available moves based on the empty space position.
 */
int main(){
      string board;
      cin >> board;
      listAvailable(board);
      return 0;
}