//! The catalog checks run by the `i18n-check` binary (localization spec: catalog
//! completeness).
//!
//! [`check_locales`] reads `locales/<lang>/*.ftl` and reports every [`Problem`]:
//!
//! - directory layout: a supported language without a directory, a directory that is not a
//!   supported language, a file that is not a `.ftl` catalog, a language without catalogs;
//! - syntax: every file must parse as Fluent without errors;
//! - parity: the same files in every language, and in each file the same messages, terms and
//!   attributes, each with a value in both languages or in neither, and using the same
//!   variables;
//! - references: every referenced message, attribute and term exists in the same language,
//!   ids are defined once per language, and `NUMBER` is the only function (the Rust runtime
//!   has no `DATETIME`; dates are formatted in code).
//!
//! The raw-literal half of the localization check (user-visible text in UI sources that does
//! not come from the catalogs) is the `vb/no-raw-literals` ESLint rule in `ui/eslint/`, run by
//! the UI lint step of `cargo xtask check`.

use std::collections::{BTreeMap, BTreeSet};
use std::fmt;
use std::fs;
use std::path::Path;

use fluent_syntax::ast;
use fluent_syntax::parser;

use crate::Lang;
use crate::catalog::line_col;

/// The functions catalogs may call: those supported by both the Rust and the UI runtime.
const ALLOWED_FUNCTIONS: &[&str] = &["NUMBER"];

/// One catalog file: its name (for example `browser.ftl`) and its Fluent source.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct SourceFile {
    /// File name inside the language directory.
    pub name: String,
    /// Fluent source text.
    pub source: String,
}

/// A defect found by the check. Paths are relative to the locales directory's parent, for
/// example `locales/vi/browser.ftl`.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Problem {
    /// A directory or file could not be read.
    Io {
        /// The path, relative to `locales/`.
        path: String,
        /// The operating-system error.
        message: String,
    },
    /// A supported language has no catalog directory.
    MissingLanguage {
        /// The language.
        lang: Lang,
    },
    /// A directory under `locales/` is not a supported language.
    UnsupportedLanguage {
        /// The directory name.
        dir: String,
    },
    /// A language directory contains something other than `.ftl` files.
    UnexpectedFile {
        /// The language.
        lang: Lang,
        /// The entry's name.
        name: String,
    },
    /// A language directory contains no catalog.
    NoCatalogs {
        /// The language.
        lang: Lang,
    },
    /// A catalog file exists in one language only.
    FileOnlyIn {
        /// The file name.
        file: String,
        /// The language that has it.
        present: Lang,
        /// The language that lacks it.
        missing: Lang,
    },
    /// A file is not valid Fluent.
    Syntax {
        /// The language.
        lang: Lang,
        /// The file name.
        file: String,
        /// 1-based line.
        line: usize,
        /// 1-based column, in characters.
        column: usize,
        /// The parser's description.
        message: String,
    },
    /// A message or term is defined twice in one language.
    Duplicate {
        /// The language.
        lang: Lang,
        /// The id (terms with their leading `-`).
        id: String,
        /// The file with the first definition.
        first: String,
        /// The file with the second definition.
        second: String,
    },
    /// A message, term or attribute exists in one language but not the other.
    MissingId {
        /// `message`, `message.attribute`, `-term` or `-term.attribute`.
        id: String,
        /// The file name.
        file: String,
        /// The language that has it.
        present: Lang,
        /// Its line in that language's file.
        line: usize,
        /// The language that lacks it.
        missing: Lang,
    },
    /// A message has a value in one language and only attributes in the other.
    ValueMismatch {
        /// The message id.
        id: String,
        /// The file name.
        file: String,
        /// The language where it has a value.
        with_value: Lang,
        /// The language where it has none.
        without_value: Lang,
    },
    /// A message or attribute uses different variables in the two languages.
    VariablesDiffer {
        /// The message, term or attribute id.
        id: String,
        /// The file name.
        file: String,
        /// The first language and its variables.
        a: (Lang, Vec<String>),
        /// The second language and its variables.
        b: (Lang, Vec<String>),
    },
    /// A pattern refers to a message, attribute, term or function that does not exist.
    UnknownReference {
        /// The language.
        lang: Lang,
        /// The file name.
        file: String,
        /// The line of the referring message or attribute.
        line: usize,
        /// The referring message or attribute.
        id: String,
        /// The reference, for example `message other-id`, `term -brand` or `function DATETIME()`.
        reference: String,
    },
}

impl fmt::Display for Problem {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            Problem::Io { path, message } => write!(f, "locales/{path}: cannot read: {message}"),
            Problem::MissingLanguage { lang } => write!(
                f,
                "locales/{lang}/ is missing: every supported language needs a catalog directory"
            ),
            Problem::UnsupportedLanguage { dir } => write!(
                f,
                "locales/{dir}/ is not a supported language (supported: {})",
                Lang::ALL.map(Lang::tag).join(", ")
            ),
            Problem::UnexpectedFile { lang, name } => write!(
                f,
                "locales/{lang}/{name}: not a Fluent catalog (catalog files end in .ftl)"
            ),
            Problem::NoCatalogs { lang } => write!(f, "locales/{lang}/ contains no .ftl catalog"),
            Problem::FileOnlyIn {
                file,
                present,
                missing,
            } => write!(
                f,
                "locales/{present}/{file} has no counterpart locales/{missing}/{file}"
            ),
            Problem::Syntax {
                lang,
                file,
                line,
                column,
                message,
            } => write!(
                f,
                "locales/{lang}/{file}:{line}:{column}: syntax error: {message}"
            ),
            Problem::Duplicate {
                lang,
                id,
                first,
                second,
            } => write!(
                f,
                "locales/{lang}/{second}: `{id}` is already defined in locales/{lang}/{first}"
            ),
            Problem::MissingId {
                id,
                file,
                present,
                line,
                missing,
            } => write!(
                f,
                "locales/{present}/{file}:{line}: `{id}` is missing from locales/{missing}/{file}"
            ),
            Problem::ValueMismatch {
                id,
                file,
                with_value,
                without_value,
            } => write!(
                f,
                "locales/{with_value}/{file}: `{id}` has a value, but in locales/{without_value}/{file} it has only attributes"
            ),
            Problem::VariablesDiffer { id, file, a, b } => write!(
                f,
                "locales/*/{file}: `{id}` uses variables [{}] in {} but [{}] in {}",
                a.1.join(", "),
                a.0,
                b.1.join(", "),
                b.0
            ),
            Problem::UnknownReference {
                lang,
                file,
                line,
                id,
                reference,
            } => write!(
                f,
                "locales/{lang}/{file}:{line}: `{id}` refers to unknown {reference}"
            ),
        }
    }
}

/// Size of one language's catalogs.
#[derive(Debug, Default, Clone, Copy, PartialEq, Eq)]
pub struct LangStats {
    /// Catalog files.
    pub files: usize,
    /// Messages (terms excluded).
    pub messages: usize,
    /// Attributes of messages.
    pub attributes: usize,
    /// Terms.
    pub terms: usize,
}

/// The outcome of a check: the problems (none means the catalogs pass) and their size.
#[derive(Debug, Default, Clone, PartialEq, Eq)]
pub struct Report {
    /// Every problem found, in a stable order.
    pub problems: Vec<Problem>,
    /// Size per language.
    pub stats: BTreeMap<Lang, LangStats>,
}

impl Report {
    /// Whether no problem was found.
    pub fn passed(&self) -> bool {
        self.problems.is_empty()
    }
}

/// Checks the catalogs in `locales_dir` (normally `<workspace>/locales`).
pub fn check_locales(locales_dir: &Path) -> Report {
    let mut problems = Vec::new();
    match fs::read_dir(locales_dir) {
        Err(e) => {
            return Report {
                problems: vec![Problem::Io {
                    path: String::new(),
                    message: e.to_string(),
                }],
                stats: BTreeMap::new(),
            };
        }
        Ok(entries) => {
            let mut dirs: Vec<String> = entries
                .flatten()
                .filter(|e| e.path().is_dir())
                .map(|e| e.file_name().to_string_lossy().into_owned())
                .filter(|name| Lang::ALL.iter().all(|l| l.tag() != name))
                .collect();
            dirs.sort();
            problems.extend(
                dirs.into_iter()
                    .map(|dir| Problem::UnsupportedLanguage { dir }),
            );
        }
    }

    let mut sources: BTreeMap<Lang, Vec<SourceFile>> = BTreeMap::new();
    for lang in Lang::ALL {
        let dir = locales_dir.join(lang.tag());
        if !dir.is_dir() {
            problems.push(Problem::MissingLanguage { lang });
            continue;
        }
        let entries = match fs::read_dir(&dir) {
            Ok(entries) => entries,
            Err(e) => {
                problems.push(Problem::Io {
                    path: format!("{lang}/"),
                    message: e.to_string(),
                });
                continue;
            }
        };
        let mut paths: Vec<_> = entries.flatten().map(|e| e.path()).collect();
        paths.sort();
        let mut files = Vec::new();
        for path in paths {
            let name = path
                .file_name()
                .map(|n| n.to_string_lossy().into_owned())
                .unwrap_or_default();
            if !(path.is_file() && path.extension().is_some_and(|x| x == "ftl")) {
                problems.push(Problem::UnexpectedFile { lang, name });
                continue;
            }
            match fs::read_to_string(&path) {
                Ok(source) => files.push(SourceFile { name, source }),
                Err(e) => problems.push(Problem::Io {
                    path: format!("{lang}/{name}"),
                    message: e.to_string(),
                }),
            }
        }
        if files.is_empty() {
            problems.push(Problem::NoCatalogs { lang });
        }
        sources.insert(lang, files);
    }

    let mut report = check_sources(&sources);
    problems.append(&mut report.problems);
    report.problems = problems;
    report
}

/// Checks catalogs given in memory, per language. Languages absent from `sources` are not
/// compared (the caller reports them).
pub fn check_sources(sources: &BTreeMap<Lang, Vec<SourceFile>>) -> Report {
    let mut problems = Vec::new();
    let mut stats = BTreeMap::new();
    // lang -> file -> parsed entries
    let mut parsed: BTreeMap<Lang, BTreeMap<String, BTreeMap<String, Entry>>> = BTreeMap::new();

    for (&lang, files) in sources {
        let mut lang_stats = LangStats {
            files: files.len(),
            ..LangStats::default()
        };
        let mut defined_in: BTreeMap<String, String> = BTreeMap::new();
        let mut by_file = BTreeMap::new();
        for file in files {
            let resource = match parser::parse(file.source.as_str()) {
                Ok(r) => r,
                Err((r, errors)) => {
                    problems.extend(errors.into_iter().map(|e| {
                        let (line, column) = line_col(&file.source, e.pos.start);
                        Problem::Syntax {
                            lang,
                            file: file.name.clone(),
                            line,
                            column,
                            message: e.to_string(),
                        }
                    }));
                    r
                }
            };
            let entries = collect_entries(&file.source, &resource, &mut lang_stats);
            for (id, entry) in &entries {
                if entry.attribute {
                    continue;
                }
                if let Some(first) = defined_in.insert(id.clone(), file.name.clone()) {
                    problems.push(Problem::Duplicate {
                        lang,
                        id: id.clone(),
                        first,
                        second: file.name.clone(),
                    });
                }
            }
            for (id, n) in &entries_duplicated_in_file(&resource) {
                if *n > 1 {
                    problems.push(Problem::Duplicate {
                        lang,
                        id: id.clone(),
                        first: file.name.clone(),
                        second: file.name.clone(),
                    });
                }
            }
            by_file.insert(file.name.clone(), entries);
        }
        stats.insert(lang, lang_stats);
        parsed.insert(lang, by_file);
    }

    for (lang, files) in &parsed {
        check_references(*lang, files, &mut problems);
    }

    let langs: Vec<Lang> = parsed.keys().copied().collect();
    for (i, &a) in langs.iter().enumerate() {
        for &b in &langs[i + 1..] {
            compare_languages(a, &parsed[&a], b, &parsed[&b], &mut problems);
        }
    }

    Report { problems, stats }
}

/// What the check needs to know about one message, term or attribute.
#[derive(Debug, Default)]
struct Entry {
    line: usize,
    attribute: bool,
    has_value: bool,
    variables: BTreeSet<String>,
    references: Vec<Reference>,
}

#[derive(Debug)]
enum Reference {
    Message(String, Option<String>),
    Term(String, Option<String>),
    Function(String),
}

/// Messages and terms of one file, keyed by `id`, `id.attribute`, `-term`, `-term.attribute`.
fn collect_entries(
    source: &str,
    resource: &ast::Resource<&str>,
    stats: &mut LangStats,
) -> BTreeMap<String, Entry> {
    let mut out = BTreeMap::new();
    let line_of = |slice: &str| {
        let offset = slice.as_ptr().addr().wrapping_sub(source.as_ptr().addr());
        line_col(source, offset).0
    };
    for item in &resource.body {
        let (id, value, attributes) = match item {
            ast::Entry::Message(m) => {
                stats.messages += 1;
                stats.attributes += m.attributes.len();
                (m.id.name.to_owned(), m.value.as_ref(), &m.attributes)
            }
            ast::Entry::Term(t) => {
                stats.terms += 1;
                (format!("-{}", t.id.name), Some(&t.value), &t.attributes)
            }
            _ => continue,
        };
        let line = match item {
            ast::Entry::Message(m) => line_of(m.id.name),
            ast::Entry::Term(t) => line_of(t.id.name),
            _ => 0,
        };
        let mut entry = Entry {
            line,
            has_value: value.is_some(),
            ..Entry::default()
        };
        if let Some(pattern) = value {
            walk_pattern(pattern, &mut entry);
        }
        for attribute in attributes {
            let mut a = Entry {
                line: line_of(attribute.id.name),
                attribute: true,
                has_value: true,
                ..Entry::default()
            };
            walk_pattern(&attribute.value, &mut a);
            out.insert(format!("{id}.{}", attribute.id.name), a);
        }
        out.insert(id, entry);
    }
    out
}

/// Ids defined more than once inside one file (the map keeps only one of them).
fn entries_duplicated_in_file(resource: &ast::Resource<&str>) -> BTreeMap<String, usize> {
    let mut counts = BTreeMap::new();
    for item in &resource.body {
        let id = match item {
            ast::Entry::Message(m) => m.id.name.to_owned(),
            ast::Entry::Term(t) => format!("-{}", t.id.name),
            _ => continue,
        };
        *counts.entry(id).or_insert(0) += 1;
    }
    counts
}

fn walk_pattern(pattern: &ast::Pattern<&str>, entry: &mut Entry) {
    for element in &pattern.elements {
        if let ast::PatternElement::Placeable { expression } = element {
            walk_expression(expression, entry);
        }
    }
}

fn walk_expression(expression: &ast::Expression<&str>, entry: &mut Entry) {
    match expression {
        ast::Expression::Select { selector, variants } => {
            walk_inline(selector, entry);
            for variant in variants {
                walk_pattern(&variant.value, entry);
            }
        }
        ast::Expression::Inline(inline) => walk_inline(inline, entry),
    }
}

fn walk_inline(inline: &ast::InlineExpression<&str>, entry: &mut Entry) {
    match inline {
        ast::InlineExpression::StringLiteral { .. }
        | ast::InlineExpression::NumberLiteral { .. } => {}
        ast::InlineExpression::FunctionReference { id, arguments } => {
            entry
                .references
                .push(Reference::Function(id.name.to_owned()));
            walk_arguments(arguments, entry);
        }
        ast::InlineExpression::MessageReference { id, attribute } => {
            entry.references.push(Reference::Message(
                id.name.to_owned(),
                attribute.as_ref().map(|a| a.name.to_owned()),
            ));
        }
        ast::InlineExpression::TermReference {
            id,
            attribute,
            arguments,
        } => {
            entry.references.push(Reference::Term(
                id.name.to_owned(),
                attribute.as_ref().map(|a| a.name.to_owned()),
            ));
            if let Some(arguments) = arguments {
                walk_arguments(arguments, entry);
            }
        }
        ast::InlineExpression::VariableReference { id } => {
            entry.variables.insert(id.name.to_owned());
        }
        ast::InlineExpression::Placeable { expression } => walk_expression(expression, entry),
    }
}

fn walk_arguments(arguments: &ast::CallArguments<&str>, entry: &mut Entry) {
    for positional in &arguments.positional {
        walk_inline(positional, entry);
    }
    for named in &arguments.named {
        walk_inline(&named.value, entry);
    }
}

fn check_references(
    lang: Lang,
    files: &BTreeMap<String, BTreeMap<String, Entry>>,
    problems: &mut Vec<Problem>,
) {
    let defined: BTreeSet<&str> = files
        .values()
        .flat_map(|entries| entries.keys().map(String::as_str))
        .collect();
    let message_has_value: BTreeSet<&str> = files
        .values()
        .flat_map(|entries| entries.iter())
        .filter(|(_, e)| !e.attribute && e.has_value)
        .map(|(id, _)| id.as_str())
        .collect();
    for (file, entries) in files {
        for (id, entry) in entries {
            for reference in &entry.references {
                let unknown = match reference {
                    Reference::Message(m, None) if !message_has_value.contains(m.as_str()) => {
                        Some(format!("message {m}"))
                    }
                    Reference::Message(m, Some(a))
                        if !defined.contains(format!("{m}.{a}").as_str()) =>
                    {
                        Some(format!("attribute {m}.{a}"))
                    }
                    Reference::Term(t, None) if !defined.contains(format!("-{t}").as_str()) => {
                        Some(format!("term -{t}"))
                    }
                    Reference::Term(t, Some(a))
                        if !defined.contains(format!("-{t}.{a}").as_str()) =>
                    {
                        Some(format!("term attribute -{t}.{a}"))
                    }
                    Reference::Function(name) if !ALLOWED_FUNCTIONS.contains(&name.as_str()) => {
                        Some(format!(
                            "function {name}() (allowed: {})",
                            ALLOWED_FUNCTIONS.join(", ")
                        ))
                    }
                    _ => None,
                };
                if let Some(reference) = unknown {
                    problems.push(Problem::UnknownReference {
                        lang,
                        file: file.clone(),
                        line: entry.line,
                        id: id.clone(),
                        reference,
                    });
                }
            }
        }
    }
}

type Files = BTreeMap<String, BTreeMap<String, Entry>>;

fn compare_languages(
    a: Lang,
    files_a: &Files,
    b: Lang,
    files_b: &Files,
    problems: &mut Vec<Problem>,
) {
    let names: BTreeSet<&String> = files_a.keys().chain(files_b.keys()).collect();
    for name in names {
        let (entries_a, entries_b) = match (files_a.get(name), files_b.get(name)) {
            (Some(x), Some(y)) => (x, y),
            (Some(_), None) => {
                problems.push(Problem::FileOnlyIn {
                    file: name.clone(),
                    present: a,
                    missing: b,
                });
                continue;
            }
            (None, Some(_)) => {
                problems.push(Problem::FileOnlyIn {
                    file: name.clone(),
                    present: b,
                    missing: a,
                });
                continue;
            }
            (None, None) => continue,
        };
        let ids: BTreeSet<&String> = entries_a.keys().chain(entries_b.keys()).collect();
        for id in ids {
            match (entries_a.get(id), entries_b.get(id)) {
                (Some(x), None) => problems.push(Problem::MissingId {
                    id: id.clone(),
                    file: name.clone(),
                    present: a,
                    line: x.line,
                    missing: b,
                }),
                (None, Some(y)) => problems.push(Problem::MissingId {
                    id: id.clone(),
                    file: name.clone(),
                    present: b,
                    line: y.line,
                    missing: a,
                }),
                (Some(x), Some(y)) => {
                    if x.has_value != y.has_value {
                        let (with_value, without_value) = if x.has_value { (a, b) } else { (b, a) };
                        problems.push(Problem::ValueMismatch {
                            id: id.clone(),
                            file: name.clone(),
                            with_value,
                            without_value,
                        });
                    }
                    if x.variables != y.variables {
                        problems.push(Problem::VariablesDiffer {
                            id: id.clone(),
                            file: name.clone(),
                            a: (a, x.variables.iter().map(|v| format!("${v}")).collect()),
                            b: (b, y.variables.iter().map(|v| format!("${v}")).collect()),
                        });
                    }
                }
                (None, None) => {}
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn sources(vi: &[(&str, &str)], en: &[(&str, &str)]) -> BTreeMap<Lang, Vec<SourceFile>> {
        let files = |list: &[(&str, &str)]| {
            list.iter()
                .map(|(name, source)| SourceFile {
                    name: name.to_string(),
                    source: source.to_string(),
                })
                .collect()
        };
        BTreeMap::from([(Lang::Vi, files(vi)), (Lang::En, files(en))])
    }

    fn problems(vi: &[(&str, &str)], en: &[(&str, &str)]) -> Vec<Problem> {
        check_sources(&sources(vi, en)).problems
    }

    #[test]
    fn matching_catalogs_pass_and_are_counted() {
        let report = check_sources(&sources(
            &[(
                "a.ftl",
                "-brand = VietBrowser\nhello = Xin chào { $name }\nbox =\n    .aria-label = Hộp\n",
            )],
            &[(
                "a.ftl",
                "-brand = VietBrowser\nhello = Hello { $name }\nbox =\n    .aria-label = Box\n",
            )],
        ));
        assert_eq!(report.problems, []);
        assert!(report.passed());
        assert_eq!(
            report.stats[&Lang::Vi],
            LangStats {
                files: 1,
                messages: 2,
                attributes: 1,
                terms: 1
            }
        );
    }

    // covers: localization/supported-ui-languages#catalog-completeness
    #[test]
    fn missing_message_and_attribute_are_reported_with_location() {
        let p = problems(
            &[("a.ftl", "one = Một\ntwo = Hai\nbox =\n    .title = Hộp\n")],
            &[(
                "a.ftl",
                "one = One\nbox =\n    .title = Box\n    .extra = Extra\n",
            )],
        );
        assert_eq!(
            p,
            [
                Problem::MissingId {
                    id: "box.extra".into(),
                    file: "a.ftl".into(),
                    present: Lang::En,
                    line: 4,
                    missing: Lang::Vi,
                },
                Problem::MissingId {
                    id: "two".into(),
                    file: "a.ftl".into(),
                    present: Lang::Vi,
                    line: 2,
                    missing: Lang::En,
                },
            ]
        );
        assert_eq!(
            p[1].to_string(),
            "locales/vi/a.ftl:2: `two` is missing from locales/en/a.ftl"
        );
    }

    #[test]
    fn file_in_one_language_only_is_reported() {
        let p = problems(
            &[("a.ftl", "x = X\n"), ("b.ftl", "y = Y\n")],
            &[("a.ftl", "x = X\n")],
        );
        assert_eq!(
            p,
            [Problem::FileOnlyIn {
                file: "b.ftl".into(),
                present: Lang::Vi,
                missing: Lang::En
            }]
        );
    }

    #[test]
    fn syntax_errors_are_reported_with_line_and_column() {
        let p = problems(
            &[("a.ftl", "x = X\ny = Lỗi }\n")],
            &[("a.ftl", "x = X\ny = Y\n")],
        );
        assert!(
            p.iter().any(|p| matches!(
                p,
                Problem::Syntax {
                    lang: Lang::Vi,
                    line: 2,
                    ..
                }
            )),
            "{p:?}"
        );
        let shown = p
            .iter()
            .find(|p| matches!(p, Problem::Syntax { .. }))
            .map(ToString::to_string)
            .unwrap_or_default();
        assert!(
            shown.starts_with("locales/vi/a.ftl:2:9: syntax error"),
            "{shown}"
        );
    }

    #[test]
    fn value_and_variable_mismatches_are_reported() {
        let p = problems(
            &[(
                "a.ftl",
                "x = Có giá trị\n    .title = T\ny = { $host } đã từ chối\n",
            )],
            &[("a.ftl", "x =\n    .title = T\ny = { $hostname } refused\n")],
        );
        assert_eq!(
            p,
            [
                Problem::ValueMismatch {
                    id: "x".into(),
                    file: "a.ftl".into(),
                    with_value: Lang::Vi,
                    without_value: Lang::En,
                },
                Problem::VariablesDiffer {
                    id: "y".into(),
                    file: "a.ftl".into(),
                    a: (Lang::Vi, vec!["$host".into()]),
                    b: (Lang::En, vec!["$hostname".into()]),
                },
            ]
        );
    }

    #[test]
    fn variables_in_select_expressions_count() {
        let p = problems(
            &[("a.ftl", "n = { $count } thẻ\n")],
            &[(
                "a.ftl",
                "n = { $count ->\n    [one] One tab\n   *[other] { $count } tabs\n}\n",
            )],
        );
        assert_eq!(p, []);
    }

    #[test]
    fn duplicates_are_reported_across_and_within_files() {
        let p = problems(
            &[("a.ftl", "x = X\n"), ("b.ftl", "x = X2\n")],
            &[("a.ftl", "x = X\nx = Again\n"), ("b.ftl", "")],
        );
        assert!(
            p.contains(&Problem::Duplicate {
                lang: Lang::Vi,
                id: "x".into(),
                first: "a.ftl".into(),
                second: "b.ftl".into()
            }),
            "{p:?}"
        );
        assert!(
            p.contains(&Problem::Duplicate {
                lang: Lang::En,
                id: "x".into(),
                first: "a.ftl".into(),
                second: "a.ftl".into()
            }),
            "{p:?}"
        );
    }

    #[test]
    fn unknown_references_and_functions_are_reported() {
        let source =
            "x = { -nope } { other } { other.attr } { DATETIME($d) } { NUMBER($n) }\nother = O\n";
        let p = problems(&[("a.ftl", source)], &[("a.ftl", source)]);
        let vi: Vec<String> = p
            .iter()
            .filter_map(|p| match p {
                Problem::UnknownReference {
                    lang: Lang::Vi,
                    reference,
                    line: 1,
                    ..
                } => Some(reference.clone()),
                _ => None,
            })
            .collect();
        assert_eq!(
            vi,
            [
                "term -nope",
                "attribute other.attr",
                "function DATETIME() (allowed: NUMBER)"
            ]
        );
    }

    #[test]
    fn references_resolve_across_files_of_one_language() {
        let p = problems(
            &[
                ("a.ftl", "-brand = VB\n"),
                ("b.ftl", "about = Về { -brand }\n"),
            ],
            &[
                ("a.ftl", "-brand = VB\n"),
                ("b.ftl", "about = About { -brand }\n"),
            ],
        );
        assert_eq!(p, []);
    }
}
