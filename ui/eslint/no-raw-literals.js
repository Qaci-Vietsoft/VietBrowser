// ESLint rule `vb/no-raw-literals`: user-visible text in the UI must come from the Fluent
// catalogs through the i18n layer (design D10/D11; localization spec: catalog completeness).
// This is the raw-literal half of the localization check; the catalog parity half is the
// `i18n-check` binary of crates/vb-i18n. Both run in `cargo xtask check`.
//
// Reported (a "raw" string is a string literal or template text containing a letter):
// - Svelte markup text nodes with a letter (`<p>Hello</p>`, `<title>VietBrowser</title>`);
//   text inside <style> is ignored, as are entities and symbols such as `&times;` or `→`;
// - raw strings in markup expressions: `{'Hello'}`, `{`${n} tabs`}`, `{ok ? 'Yes' : 'No'}`;
// - raw values of user-visible attributes, on elements and components alike:
//   `aria-label="Close"`, `title="{n} items"`, `placeholder={'Search'}`;
// - in scripts: raw strings assigned to user-visible DOM properties (`el.textContent = 'Hi'`,
//   `document.title = 'Hi'`) or passed to `setAttribute('aria-label', 'Hi')`.
//
// Text from the catalogs is fine: `{t('nav-back')}`, `aria-label={t('omnibox.aria-label')}`.
// Not detected: raw strings that reach the DOM indirectly (a script constant rendered as
// `{label}`, props passed through other names); code review covers those.
// A genuine exception takes an `eslint-disable-next-line vb/no-raw-literals` comment with a
// reason.

const LETTER = /\p{L}/u;

/** Attributes whose value is shown or announced to the user. */
export const VISIBLE_ATTRIBUTES = new Set([
  'alt',
  'aria-braillelabel',
  'aria-brailleroledescription',
  'aria-description',
  'aria-label',
  'aria-placeholder',
  'aria-roledescription',
  'aria-valuetext',
  'label',
  'placeholder',
  'title',
]);

/** DOM properties whose value is shown or announced to the user. */
const VISIBLE_PROPERTIES = new Set([
  'ariaDescription',
  'ariaLabel',
  'ariaPlaceholder',
  'ariaRoleDescription',
  'ariaValueText',
  'innerText',
  'placeholder',
  'textContent',
]);

/**
 * The first raw user-visible string in an expression, or null.
 * @param {any} node
 * @returns {string | null}
 */
function rawString(node) {
  if (!node) return null;
  switch (node.type) {
    case 'Literal':
      return typeof node.value === 'string' && LETTER.test(node.value) ? node.value : null;
    case 'TemplateLiteral': {
      const text = node.quasis.map((q) => q.value.cooked ?? q.value.raw).join('');
      return LETTER.test(text) ? text : null;
    }
    case 'ConditionalExpression':
      return rawString(node.consequent) ?? rawString(node.alternate);
    case 'LogicalExpression':
      return rawString(node.left) ?? rawString(node.right);
    case 'BinaryExpression':
      return node.operator === '+' ? (rawString(node.left) ?? rawString(node.right)) : null;
    case 'TSAsExpression':
    case 'TSNonNullExpression':
    case 'TSSatisfiesExpression':
      return rawString(node.expression);
    default:
      return null;
  }
}

/** @param {any} node */
function propertyName(node) {
  if (node?.type !== 'MemberExpression') return null;
  if (!node.computed && node.property.type === 'Identifier') return node.property.name;
  if (node.computed && node.property.type === 'Literal') return String(node.property.value);
  return null;
}

/** @param {string} text */
function shorten(text) {
  const t = text.trim().replace(/\s+/gu, ' ');
  return t.length > 40 ? `${t.slice(0, 37)}...` : t;
}

/** @type {import('eslint').Rule.RuleModule} */
export default {
  meta: {
    type: 'problem',
    docs: {
      description: 'Require user-visible UI text to come from the localization catalogs',
    },
    schema: [],
    messages: {
      text: "User-visible text \"{{text}}\" must come from the localization catalog: use {t('message-id')} (design D10/D11).",
      attribute:
        "Attribute {{name}}=\"{{text}}\" is user-visible: use {{name}}={t('message-id')} (design D10/D11).",
      property:
        "{{name}} = \"{{text}}\" is user-visible: use t('message-id') (design D10/D11).",
      setAttribute:
        "setAttribute('{{name}}', \"{{text}}\") is user-visible: use t('message-id') (design D10/D11).",
    },
  },
  create(context) {
    /** @param {any} node @param {string} messageId @param {Record<string, string>} data */
    const report = (node, messageId, data) => context.report({ node, messageId, data });
    return {
      /** @param {any} node */
      SvelteText(node) {
        if (node.parent?.type === 'SvelteStyleElement') return;
        if (LETTER.test(node.value)) report(node, 'text', { text: shorten(node.value) });
      },
      /** @param {any} node */
      SvelteMustacheTag(node) {
        // Attribute values are checked with their attribute; {@html} is forbidden elsewhere.
        if (node.kind !== 'text' || node.parent?.type === 'SvelteAttribute') return;
        const raw = rawString(node.expression);
        if (raw !== null) report(node, 'text', { text: shorten(raw) });
      },
      /** @param {any} node */
      SvelteAttribute(node) {
        const name = String(node.key?.name ?? '');
        if (!VISIBLE_ATTRIBUTES.has(name.toLowerCase())) return;
        for (const part of node.value ?? []) {
          const raw =
            part.type === 'SvelteLiteral'
              ? LETTER.test(part.value)
                ? part.value
                : null
              : part.type === 'SvelteMustacheTag'
                ? rawString(part.expression)
                : null;
          if (raw !== null) {
            report(part, 'attribute', { name, text: shorten(raw) });
          }
        }
      },
      /** @param {any} node */
      AssignmentExpression(node) {
        const name = propertyName(node.left);
        const isDocumentTitle =
          name === 'title' && node.left.object?.type === 'Identifier' && node.left.object.name === 'document';
        if (name === null || !(VISIBLE_PROPERTIES.has(name) || isDocumentTitle)) return;
        const raw = rawString(node.right);
        if (raw !== null) report(node.right, 'property', { name, text: shorten(raw) });
      },
      /** @param {any} node */
      CallExpression(node) {
        if (propertyName(node.callee) !== 'setAttribute' || node.arguments.length < 2) return;
        const [attribute, value] = node.arguments;
        if (attribute.type !== 'Literal' || typeof attribute.value !== 'string') return;
        if (!VISIBLE_ATTRIBUTES.has(attribute.value.toLowerCase())) return;
        const raw = rawString(value);
        if (raw !== null) report(value, 'setAttribute', { name: attribute.value, text: shorten(raw) });
      },
    };
  },
};
