//! Huffman code lengths of at most a limit, and the canonical codes they give.

/// The heap of node indices ordered by weight, with `node` added at its end and moved up.
fn heap_push(heap: &mut [usize], size: &mut usize, weights: &[u32], node: usize) {
    let mut at = *size;
    *size += 1;
    heap[at] = node;
    while at != 0 && weights[heap[(at - 1) / 2]] > weights[heap[at]] {
        let up = (at - 1) / 2;
        heap.swap(up, at);
        at = up;
    }
}

/// The lightest node taken off the heap, the last one moved to the top and down.
fn heap_pop(heap: &mut [usize], size: &mut usize, weights: &[u32]) -> usize {
    let lightest = heap[0];
    *size -= 1;
    heap[0] = heap[*size];
    let mut at = 0;
    loop {
        let left = 2 * at + 1;
        let right = left + 1;
        let mut smallest = at;
        if left < *size && weights[heap[left]] < weights[heap[smallest]] {
            smallest = left;
        }
        if right < *size && weights[heap[right]] < weights[heap[smallest]] {
            smallest = right;
        }
        if smallest == at {
            break;
        }
        heap.swap(smallest, at);
        at = smallest;
    }
    lightest
}

/// Code lengths of at most `limit` for `freq` into `lengths`: when the tree is deeper the counts are halved and the
/// tree built again; none or one symbol used gives two codes of length 1 (C's gzd_lengths).
pub fn compute_lengths(freq: &[u32], limit: u32, lengths: &mut [u8]) {
    let n = freq.len();
    let mut counts = [0u32; 288];
    let mut used = 0;
    let mut last = n;
    for (i, &count) in freq.iter().enumerate() {
        counts[i] = count;
        lengths[i] = 0;
        if count != 0 {
            used += 1;
            last = i;
        }
    }
    if used < 2 {
        let a = if last < n { last } else { 0 };
        let b = if a != 0 { 0 } else { 1 };
        lengths[a] = 1;
        lengths[b] = 1;
        return;
    }
    loop {
        let mut weights = [0u32; 2 * 288];
        let mut parent = [0usize; 2 * 288];
        let mut depth = [0u32; 2 * 288];
        let mut symbols = [0usize; 288];
        let mut heap = [0usize; 288];
        let mut leaves = 0;
        let mut size = 0;
        for (i, &count) in counts[..n].iter().enumerate() {
            if count != 0 {
                symbols[leaves] = i;
                weights[leaves] = count;
                leaves += 1;
            }
        }
        for i in 0..leaves {
            heap_push(&mut heap, &mut size, &weights, i);
        }
        let mut next = leaves;
        while size > 1 {
            let first = heap_pop(&mut heap, &mut size, &weights);
            let second = heap_pop(&mut heap, &mut size, &weights);
            weights[next] = weights[first].wrapping_add(weights[second]);
            parent[first] = next;
            parent[second] = next;
            heap_push(&mut heap, &mut size, &weights, next);
            next += 1;
        }
        let root = next - 1;
        let mut deepest = 0;
        depth[root] = 0;
        // a parent is made after its children
        let mut node = root;
        while node > 0 {
            node -= 1;
            depth[node] = depth[parent[node]] + 1;
        }
        for &node_depth in &depth[..leaves] {
            if node_depth > deepest {
                deepest = node_depth;
            }
        }
        if deepest <= limit {
            for (&symbol, &leaf_depth) in symbols[..leaves].iter().zip(&depth[..leaves]) {
                lengths[symbol] = leaf_depth as u8;
            }
            return;
        }
        for count in &mut counts[..n] {
            if *count != 0 {
                *count = count.wrapping_add(1) >> 1;
            }
        }
    }
}

/// The canonical code of each length, bits reversed for the LSB-first writer (C's gzd_codes).
pub fn compute_codes(lengths: &[u8], codes: &mut [u16]) {
    let mut count = [0u32; 16];
    let mut next = [0u32; 16];
    let mut code = 0u32;
    for &length in lengths {
        count[usize::from(length)] += 1;
    }
    count[0] = 0;
    for (bits, slot) in next.iter_mut().enumerate().skip(1) {
        code = (code + count[bits - 1]) << 1;
        *slot = code;
    }
    for (i, &length) in lengths.iter().enumerate() {
        codes[i] = 0;
        if length == 0 {
            continue;
        }
        let mut value = next[usize::from(length)];
        next[usize::from(length)] += 1;
        let mut reversed = 0u32;
        for _ in 0..length {
            reversed = (reversed << 1) | (value & 1);
            value >>= 1;
        }
        codes[i] = reversed as u16;
    }
}
