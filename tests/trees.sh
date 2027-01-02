#!/bin/sh
# Records that hold lists of their own type.
set -eu
nave=$PWD/build/nave
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cd "$tmp"
cat > tree.nave <<'P'
record Tree
    value: Int
    children: List[Tree]
end

record Team
    lead: Person
    parts: List[Team]
    rows: List[List[Person]]
end

record Person
    name: Text
    teams: List[Team]
end

record ResultTeam
    ok: Bool
    value: Team
    error: Text
end

unit Sum
    tree: Tree
    out Int
    var total = tree.value
    for child in tree.children
        set total = total + Sum(child)
    end
    => total
end

unit Find
    found: Bool
    out ResultTeam
    if not found
        => fail "no team"
    end
    let ann = Person("Ann", [])
    let inner = Team(ann, [], [[ann], []])
    => Team(Person("Bo", [inner]), parts: [inner], rows: [])
end

unit Main
    out List[Text]
    let tree = Tree(1, [Tree(2, []), Tree(3, [Tree(4, [])])])
    => [toText(Sum(tree)), toJson(Tree(tree, value: 9)), toJson(Find(true).value), toJson(Find(false))]
end
P
cat > expected <<'P'
[10, {"value":9,"children":[{"value":2,"children":[]},{"value":3,"children":[{"value":4,"children":[]}]}]}, {"lead":{"name":"Bo","teams":[{"lead":{"name":"Ann","teams":[]},"parts":[],"rows":[[{"name":"Ann","teams":[]}],[]]}]},"parts":[{"lead":{"name":"Ann","teams":[]},"parts":[],"rows":[[{"name":"Ann","teams":[]}],[]]}],"rows":[]}, {"ok":false,"value":{"lead":{"name":"","teams":[]},"parts":[],"rows":[]},"error":"no team"}]
P
# A chain of a million records is built, searched by the collector and followed.
cat > chain.nave <<'P'
record Node
    value: Int
    next: List[Node]
    name: Text
end

unit Build
    left: Int
    node: Node
    out Node
    if left == 0
        => node
    end
    => Build(left - 1, Node(left, [node], "n" + toText(left)))
end

unit Length
    node: Node
    count: Int
    out Int
    if size(node.next) == 0
        => count
    end
    => Length(node.next[0], count + 1)
end

unit Main
    out Int
    let first = Build(1000000, Node(0, [], ""))
    => Length(first, 0) + Length(Build(200000, first), 0)
end
P
for backend in native c; do
    "$nave" run tree.nave --backend $backend | diff expected -
    NAVE_GC_STRESS=7 "$nave" run tree.nave --backend $backend | diff expected -
    [ "$(NAVE_GC_STRESS= "$nave" run chain.nave --backend $backend)" = 2200000 ]
done
# A record that contains itself directly has no smallest value.
printf 'record A\n    b: B\nend\nrecord B\n    a: A\nend\nunit Main\n    out Int\n    => 1\nend\n' > cycle.nave
if "$nave" check cycle.nave 2> error; then exit 1; fi
grep -q 'record A cannot contain itself, use a field of type List\[A\]' error
echo "Tree checks passed"
