package main

import (
	"encoding/json"
	"fmt"
	"strconv"
)

type Item struct {
	ID   int    `json:"id"`
	Name string `json:"name"`
	Tags []int  `json:"tags"`
}

func main() {
	var items []Item
	for i := 0; i < 200000; i++ {
		items = append(items, Item{i, "item " + strconv.Itoa(i), []int{i, 1}})
	}
	data, err := json.Marshal(items)
	if err != nil {
		panic(err)
	}
	fmt.Println(len(data))
}
