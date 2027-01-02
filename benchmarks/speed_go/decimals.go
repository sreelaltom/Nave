package main

import "fmt"

func main() {
	x, y := 1.0, 0.0
	for i := 0; i < 5000000; i++ {
		speed := 1 - (x*x + y*y)
		x = x - y*0.001
		y = y + x*0.001 + speed*0.0001
	}
	fmt.Printf("%.9f\n", x)
}
