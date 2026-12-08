// Local ESLint plugin `vb` with project rules (wired in ../eslint.config.js).
import noRawLiterals from './no-raw-literals.js';

export default {
  meta: { name: 'eslint-plugin-vb' },
  rules: {
    'no-raw-literals': noRawLiterals,
  },
};
