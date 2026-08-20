Gary Chen
811424617

Compile: make
run: tar -xvf examples.tar.gz
run: ./proj4.out in1.txt out1.txt 10 1(these 2 numbers can change) ; diff out1.txt correctOut1.txt(file up to you) | wc -c;



This project finds all the diagonal segments in a grid that equals a given value. It checks both left down and right down diagonials
like we did in class. The segments that are matching keep their own values while the others are changed to 0.


My approach:
    - Each thread processes a number of diagonials and it then writes its own grid
    - The results are all merged after all the threads are done.
    - When larger grids are used, I ran it with more threads. 1 is the slowest and 3 is the fastest.
