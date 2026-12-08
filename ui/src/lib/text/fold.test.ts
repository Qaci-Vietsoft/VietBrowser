import { describe, expect, it } from 'vitest';
import { fold, matchesAllWords, nfc } from './fold';

describe('fold', () => {
  it('removes Vietnamese diacritics, folds đ and lowercases', () => {
    expect(fold('Hướng dẫn nấu phở')).toBe('huong dan nau pho');
    expect(fold('Đường sách Đà Lạt')).toBe('duong sach da lat');
  });

  it('treats precomposed and decomposed text alike', () => {
    const decomposed = 'Tiếng Việt'.normalize('NFD');
    expect(fold(decomposed)).toBe(fold('Tiếng Việt'));
    expect(nfc(decomposed)).toBe('Tiếng Việt');
  });
});

describe('matchesAllWords', () => {
  it('requires every word, in any order', () => {
    expect(matchesAllWords('Công cụ tìm kiếm', 'kiem tim')).toBe(true);
    expect(matchesAllWords('Công cụ tìm kiếm', 'tim trang')).toBe(false);
    expect(matchesAllWords('anything', '   ')).toBe(true);
  });
});
