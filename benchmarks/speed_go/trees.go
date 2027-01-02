package main

import "fmt"

type Node struct {
	children []*Node
}

func build(depth int) *Node {
	if depth == 0 {
		return &Node{}
	}
	return &Node{[]*Node{build(depth - 1), build(depth - 1)}}
}

func count(node *Node) int {
	total := 1
	for _, child := range node.children {
		total += count(child)
	}
	return total
}

func main() {
	total := 0
	for i := 0; i < 40; i++ {
		total += count(build(16))
	}
	fmt.Println(total)
}
