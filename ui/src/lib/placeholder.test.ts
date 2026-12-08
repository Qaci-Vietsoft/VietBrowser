import { describe, expect, it } from 'vitest';
import { render } from '@testing-library/svelte';
import App from '../App.svelte';

describe('scaffold', () => {
  it('renders the placeholder shell with an accessible name', () => {
    const { getByRole } = render(App);
    expect(getByRole('main', { name: 'VietBrowser' })).toBeTruthy();
  });
});
