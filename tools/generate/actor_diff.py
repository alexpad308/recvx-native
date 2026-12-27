"""Exact character spans for PS2 actor adaptation receipts."""

from difflib import Match, SequenceMatcher


class _ActorMatcher(SequenceMatcher):
    """SequenceMatcher without junk. Keep its partition and tie ordering."""

    def find_longest_match(self, alo=0, ahi=None, blo=0, bhi=None):
        a, b = self.a, self.b
        if ahi is None:
            ahi = len(a)
        if bhi is None:
            bhi = len(b)
        if (ahi - alo) * (bhi - blo) < 4096:
            return super().find_longest_match(alo, ahi, blo, bhi)
        if ahi - alo == bhi - blo and a[alo:ahi] == b[blo:bhi]:
            return Match(alo, blo, ahi - alo)

        # Suffix automaton for this B interval. Each state stores the first
        # end position of its substrings. Splitting a state preserves it.
        edges, link, length, first = [{}], [-1], [0], [blo]
        last = 0
        for j in range(blo, bhi):
            ch = b[j]
            cur = len(edges)
            edges.append({})
            length.append(length[last] + 1)
            first.append(j)
            link.append(0)
            p = last
            last = cur
            while p >= 0 and ch not in edges[p]:
                edges[p][ch] = cur
                p = link[p]
            if p < 0:
                continue
            q = edges[p][ch]
            if length[p] + 1 == length[q]:
                link[cur] = q
                continue
            clone = len(edges)
            edges.append(edges[q].copy())
            link.append(link[q])
            length.append(length[p] + 1)
            first.append(first[q])
            while p >= 0 and edges[p].get(ch) == q:
                edges[p][ch] = clone
                p = link[p]
            link[cur] = link[q] = clone

        # Scan A in source order. Strict improvement retains the earliest
        # A start on ties, then the earliest B start via first[state].
        state = run = best = 0
        left, right = alo, blo
        for i in range(alo, ahi):
            ch = a[i]
            while state and ch not in edges[state]:
                state = link[state]
                run = length[state]
            state = edges[state].get(ch, 0)
            run = run + 1 if state else 0
            if run > best:
                best = run
                left, right = i + 1 - run, first[state] + 1 - run
        return Match(left, right, best)


def actor_opcodes(original, adapted):
    return _ActorMatcher(None, original, adapted, autojunk=False).get_opcodes()
