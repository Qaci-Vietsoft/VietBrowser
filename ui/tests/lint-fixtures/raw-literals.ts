export function label(el: HTMLElement, n: number): void {
  el.textContent = 'Hello';
  el.setAttribute('aria-label', `Close ${n}`);
  document.title = 'VietBrowser';
  // Not user-visible: allowed.
  el.setAttribute('data-kind', 'tab');
  el.id = 'main';
}
