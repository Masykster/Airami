/**
 * Smooth SVG path through the points, which must be sorted by x. Uses monotone cubic interpolation
 * (Fritsch-Butland), so the curve never swings past a reading.
 */
export function smoothPath(xy: Array<[number, number]>): string {
	const slopes = xy.slice(1).map(([x, y], i) => (y - xy[i][1]) / (x - xy[i][0]));
	const tangents = xy.map((_, i) => {
		const before = slopes[i - 1] ?? slopes[i];
		const after = slopes[i] ?? slopes[i - 1];
		return before * after <= 0 ? 0 : 2 / (1 / before + 1 / after);
	});

	let d = `M${xy[0].map(round).join(',')}`;
	for (let i = 1; i < xy.length; i++) {
		const [x0, y0] = xy[i - 1];
		const [x1, y1] = xy[i];
		const third = (x1 - x0) / 3;
		const curve = [x0 + third, y0 + tangents[i - 1] * third, x1 - third, y1 - tangents[i] * third, x1, y1];
		d += `C${curve.map(round).join(',')}`;
	}
	return d;
}

function round(n: number): string {
	return n.toFixed(1);
}
