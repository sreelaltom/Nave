package main

import "fmt"

func makeMatrix(size, seed int) [][]int {
	var rows [][]int
	for i := 0; i < size; i++ {
		var row []int
		for j := 0; j < size; j++ {
			row = append(row, (i*seed+j)%10)
		}
		rows = append(rows, row)
	}
	return rows
}

func main() {
	a := makeMatrix(160, 3)
	b := makeMatrix(160, 7)
	total := 0
	for i := 0; i < 160; i++ {
		for j := 0; j < 160; j++ {
			sum := 0
			for k := 0; k < 160; k++ {
				sum += a[i][k] * b[k][j]
			}
			total += sum % 7
		}
	}
	fmt.Println(total)
}
