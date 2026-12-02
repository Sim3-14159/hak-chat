#include <ncurses.h>

#define FrameCount 4
#define ArtHeight 4 // make this variable later
#define ArtWidth 4 // make this variable later
#define loopCount 1000 // make this variable later

int main(void) {
    const char *frames[FrameCount][ArtHeight] = /* i might be the dumbest person alive CAUSE I FORGOT THIS = BEFORE :( */{
        {}, // hit enter inside curly braces and paste art here
        {}, // hit enter inside curly braces and paste art here
        {}, // hit enter inside curly braces and paste art here
        {} // hit enter inside curly braces and paste art here
    };


   initscr(); // init screen
   noecho(); // no echo

   int maxY, maxX; // hehe maxX looks funny
   getmaxyx(stdscr /* means STanDard SCReen */, maxY, maxX); // fills in maxY and maxX with terminal's current height and with (y and x) (its y and then x because ncurses does height and then width lol) (also its getmaxYx and not getmaxXy lol so y comes first)

   // starting pos
   int y = maxY - ArtHeight;
   int x = (maxX - ArtWidth) /2;
   int frame = 0; // init frame = frame 0

   for (int i = 0; i < loopCount; i++) {
       erase();
    
       for (int row = 0; row < ArtHeight; row++) {
           mvaddstr(y + row, x, frames[frame][row]);
       }
    
       refresh(); // given the habit of ncurses commands to be friggin convoluted nand long this one actually makes sense lol
       napms(150); // haha the code is napping now (NAPms)
    
       // go to next frame (0 -> 1 -> 2 ... -> n)
       frame = (frame + 1) % FrameCount;
    }
}