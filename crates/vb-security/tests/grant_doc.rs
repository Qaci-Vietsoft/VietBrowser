//! The documented grant table in docs/architecture/trust-boundaries.md matches the implementation
//! (task 2.8).

use vb_protocol::CommandType;
use vb_security::Grantee;
use vb_security::grants::is_granted;

const DOC: &str = include_str!("../../../docs/architecture/trust-boundaries.md");

#[test]
fn documented_grant_table_matches_the_implementation() {
    let after = DOC
        .split("## Grant matrix")
        .nth(1)
        .expect("grant matrix section");
    let section = after.split("\n## ").next().unwrap_or(after);
    let mut lines = section.lines().filter(|l| l.starts_with('|'));
    let header: Vec<&str> = lines
        .next()
        .expect("header")
        .split('|')
        .map(str::trim)
        .filter(|c| !c.is_empty())
        .collect();
    let expected_header: Vec<&str> = std::iter::once("Command")
        .chain(Grantee::ALL.iter().map(|g| g.label()))
        .collect();
    assert_eq!(header, expected_header);
    lines.next(); // separator

    let mut seen = Vec::new();
    for line in lines {
        let cells: Vec<&str> = line
            .split('|')
            .map(str::trim)
            .filter(|c| !c.is_empty())
            .collect();
        let name = cells[0].trim_matches('`');
        let ty = CommandType::from_wire(name)
            .unwrap_or_else(|| panic!("documented command {name} does not exist"));
        assert_eq!(cells.len(), 1 + Grantee::ALL.len(), "{line}");
        for (g, cell) in Grantee::ALL.iter().zip(&cells[1..]) {
            let documented = match *cell {
                "yes" | "subset" => true,
                "no" => false,
                other => panic!("unknown cell {other} in {line}"),
            };
            assert_eq!(documented, is_granted(*g, ty), "{name} / {}", g.label());
        }
        seen.push(ty);
    }
    for t in CommandType::ALL {
        assert!(
            seen.contains(t),
            "{} has no row in trust-boundaries.md",
            t.as_str()
        );
    }
    assert_eq!(seen.len(), CommandType::ALL.len(), "duplicate rows");
}
