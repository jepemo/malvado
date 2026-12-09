/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \\
 * | || || ( ( | | |\ V ( ( | ( (_| | |_| |
 * |_||_||_\|_||_|_| \_/ \_||_|\____|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#include "malvado/malvado.h"
#include <math.h>

static int finite3(double a, double b, double c)
{
    return isfinite(a) && isfinite(b) && isfinite(c);
}

static MvResult output(double value, double *out)
{
    if (!out) return MV_INVALID_ARGUMENT;
    if (!isfinite(value)) return MV_OVERFLOW;
    *out = value;
    return MV_OK;
}

/* Recover the low part of a finite, rounded subtraction. */
static double difference_error(double a, double b, double difference)
{
    double b_part = a - difference;
    return (a - (difference + b_part)) + (b_part - b);
}

typedef struct { double fraction; int exponent; } ScaledNumber;

static ScaledNumber scaled_value(double value)
{
    ScaledNumber result;
    result.fraction = frexp(value, &result.exponent);
    return result;
}

static ScaledNumber scaled_difference(double a, double b)
{
    double difference = a - b;
    if (isfinite(difference)) {
        ScaledNumber result;
        result.fraction = frexp(difference, &result.exponent);
        return result;
    }
    double scale = fmax(fabs(a), fabs(b));
    int scale_exponent, difference_exponent;
    double scale_fraction = frexp(scale, &scale_exponent);
    double normalized = a / scale - b / scale;
    double difference_fraction = frexp(normalized, &difference_exponent);
    ScaledNumber result = {scale_fraction * difference_fraction,
                           scale_exponent + difference_exponent};
    result.fraction = frexp(result.fraction, &difference_exponent);
    result.exponent += difference_exponent;
    return result;
}

static ScaledNumber scaled_product_quotient(ScaledNumber a, ScaledNumber b,
                                           ScaledNumber denominator)
{
    int adjust;
    double fraction = frexp((a.fraction * b.fraction) / denominator.fraction, &adjust);
    ScaledNumber result = {
        fraction,
        a.exponent + b.exponent - denominator.exponent + adjust
    };
    return result;
}

static ScaledNumber scaled_sum(ScaledNumber a, ScaledNumber b)
{
    if (a.fraction == 0) return b;
    if (b.fraction == 0) return a;
    if (a.exponent < b.exponent) {
        ScaledNumber temporary = a;
        a = b;
        b = temporary;
    }
    double fraction = a.fraction + scalbn(b.fraction, b.exponent - a.exponent);
    int adjust;
    fraction = frexp(fraction, &adjust);
    ScaledNumber result = {fraction, a.exponent + adjust};
    return result;
}

static double scaled_to_double(ScaledNumber value)
{
    return scalbn(value.fraction, value.exponent);
}

MvResult mv_lerp(double a, double b, double amount, double *out)
{
    if (!finite3(a, b, amount) || !out) return MV_INVALID_ARGUMENT;
    if (amount == 0) return output(a, out);
    if (amount == 1) return output(b, out);
    double value;
    if (signbit(a) == signbit(b)) {
        value = fma(b - a, amount, a);
    } else {
        ScaledNumber difference = scaled_difference(b, a);
        ScaledNumber product = scaled_product_quotient(
            difference, scaled_value(amount), scaled_value(1));
        value = scaled_to_double(scaled_sum(scaled_value(a), product));
    }
    return output(value, out);
}

MvResult mv_inverse_lerp(double a, double b, double value, double *out)
{
    if (!finite3(a, b, value) || !out || a == b) return MV_INVALID_ARGUMENT;
    double result;
    if (isfinite(b - a) && isfinite(value - a)) result = (value - a) / (b - a);
    else {
        double scale = fmax(fmax(fabs(a), fabs(b)), fabs(value));
        result = (value / scale - a / scale) / (b / scale - a / scale);
    }
    return output(result, out);
}

MvResult mv_clamp(double value, double minimum, double maximum, double *out)
{
    if (!finite3(value, minimum, maximum) || !out || minimum > maximum)
        return MV_INVALID_ARGUMENT;
    return output(value < minimum ? minimum : value > maximum ? maximum : value, out);
}

MvResult mv_wrap(double value, double minimum, double maximum, double *out)
{
    if (!finite3(value, minimum, maximum) || !out || minimum >= maximum)
        return MV_INVALID_ARGUMENT;
    if (value >= minimum && value < maximum) return output(value, out);
    if (value == maximum) return output(minimum, out);
    double width = maximum - minimum;
    if (!isfinite(width)) {
        double result = value >= maximum
            ? minimum + (value - maximum)
            : maximum - (minimum - value);
        return output(result, out);
    }
    double difference = value - minimum;
    /* A finite subtraction can still lose the offset that determines the remainder. */
    double remainder;
    if (isfinite(difference) && difference_error(value, minimum, difference) == 0) {
        remainder = fmod(difference, width);
    } else {
        double value_remainder = fmod(value, width);
        double minimum_remainder = fmod(minimum, width);
        double difference_remainder = value_remainder - minimum_remainder;
        if (isfinite(difference_remainder)) {
            remainder = fmod(difference_remainder, width);
        } else {
            double positive = value_remainder >= 0 ? value_remainder : value_remainder + width;
            double origin = minimum_remainder >= 0 ? minimum_remainder : minimum_remainder + width;
            if (positive >= width) positive = 0;
            if (origin >= width) origin = 0;
            double offset = positive >= origin ? positive - origin : width - (origin - positive);
            remainder = value > minimum ? offset : (offset == 0 ? 0 : offset - width);
        }
    }
    double offset = remainder < 0 ? width + remainder : remainder;
    double result = minimum + offset;
    if (result >= maximum && remainder != 0) result = nextafter(maximum, minimum);
    if (result < minimum) result = minimum;
    return output(result, out);
}

MvResult mv_remap(double value, double input_minimum, double input_maximum,
                  double output_minimum, double output_maximum, double *out)
{
    if (!finite3(value, input_minimum, input_maximum) || !isfinite(output_minimum) ||
        !isfinite(output_maximum) || !out || input_minimum == input_maximum)
        return MV_INVALID_ARGUMENT;
    if (value == input_minimum) return output(output_minimum, out);
    if (value == input_maximum) return output(output_maximum, out);
    ScaledNumber numerator = scaled_difference(value, input_minimum);
    ScaledNumber denominator = scaled_difference(input_maximum, input_minimum);
    ScaledNumber output_delta = scaled_difference(output_maximum, output_minimum);
    ScaledNumber offset = scaled_product_quotient(output_delta, numerator, denominator);
    ScaledNumber mapped = scaled_sum(scaled_value(output_minimum), offset);
    return output(scaled_to_double(mapped), out);
}

MvResult mv_approach(double value, double target, double maximum_delta, double *out)
{
    if (!finite3(value, target, maximum_delta) || !out || maximum_delta < 0)
        return MV_INVALID_ARGUMENT;
    double delta = target - value;
    if (delta == 0 || fabs(delta) <= maximum_delta) return output(target, out);
    return output(value + copysign(maximum_delta, delta), out);
}

MvResult mv_normalize_angle(double angle, double *out)
{
    if (!isfinite(angle) || !out) return MV_INVALID_ARGUMENT;
    double value = fmod(angle, 360.0);
    if (value < 0) value += 360.0;
    if (value >= 360.0 || value == 0)
        value = 0;
    return output(value, out);
}

MvResult mv_angle_difference(double from, double to, double *out)
{
    if (!finite3(from, to, 0) || !out) return MV_INVALID_ARGUMENT;
    double start = remainder(from, 360.0), target = remainder(to, 360.0);
    double delta = target - start;
    if (fabs(delta) == 180.0 && difference_error(target, start, delta) > 0) {
        /* This is a counterclockwise near-tie rounded to a half-turn.
         * Keep its sign without returning the excluded endpoint -180. */
        return output(nextafter(-180.0, 0), out);
    }
    delta = remainder(delta, 360.0);
    if (delta <= -180.0) delta = 180.0;
    return output(delta, out);
}

static double modular_product(double value, double multiplier)
{
    int exponent;
    double fraction = frexp(multiplier, &exponent);
    double result = fmod(value, 360.0) * fraction;
    if (exponent < 0) return scalbn(result, exponent);
    for (int i = 0; i < exponent; ++i) {
        result = fmod(result * 2.0, 360.0);
    }
    return result;
}

MvResult mv_lerp_angle(double from, double to, double amount, double *out)
{
    if (!finite3(from, to, amount) || !out) return MV_INVALID_ARGUMENT;
    if (amount == 1) return mv_normalize_angle(to, out);
    double start;
    MvResult result = mv_normalize_angle(from, &start);
    if (result != MV_OK) return result;
    double delta;
    result = mv_angle_difference(from, to, &delta);
    if (result != MV_OK) return result;
    return mv_normalize_angle(start + modular_product(delta, amount), out);
}

MvResult mv_angle_towards(double from, double to, double maximum_delta, double *out)
{
    if (!finite3(from, to, maximum_delta) || !out || maximum_delta < 0)
        return MV_INVALID_ARGUMENT;
    double delta;
    MvResult result = mv_angle_difference(from, to, &delta);
    if (result != MV_OK) return result;
    if (fabs(delta) <= maximum_delta) return mv_normalize_angle(to, out);
    return mv_normalize_angle(remainder(from, 360.0) + copysign(maximum_delta, delta), out);
}

MvResult mv_displacement(double angle, double distance, double *dx, double *dy)
{
    if (!finite3(angle, distance, 0) || !dx || !dy || dx == dy)
        return MV_INVALID_ARGUMENT;
    double heading = fmod(angle, 360.0);
    if (heading < 0) heading += 360.0;
    double x, y;
    if (heading == 0) {
        x = distance;
        y = 0;
    } else if (heading == 90) {
        x = 0;
        y = distance;
    } else if (heading == 180) {
        x = -distance;
        y = 0;
    } else if (heading == 270) {
        x = 0;
        y = -distance;
    } else {
        double radians = heading * (3.14159265358979323846 / 180.0);
        x = cos(radians) * distance;
        y = sin(radians) * distance;
    }
    if (!isfinite(x) || !isfinite(y)) return MV_OVERFLOW;
    *dx = x == 0 ? 0 : x;
    *dy = y == 0 ? 0 : y;
    return MV_OK;
}

MvResult mv_distance(double x1, double y1, double x2, double y2, double *out)
{
    if (!finite3(x1, y1, x2) || !isfinite(y2) || !out)
        return MV_INVALID_ARGUMENT;
    double dx = x2 - x1, dy = y2 - y1;
    double value = hypot(dx, dy);
    return output(value, out);
}

static void scaled_delta(double a, double b, double *dx, double *dy, double c, double d)
{
    double scale = fmax(fmax(fabs(a), fabs(b)), fmax(fabs(c), fabs(d)));
    if (scale == 0) { *dx = *dy = 0; return; }
    *dx = b / scale - a / scale;
    *dy = d / scale - c / scale;
}

static void coordinate_delta(double x1, double y1, double x2, double y2,
                             double *dx, double *dy)
{
    double x = x2 - x1, y = y2 - y1;
    if (isfinite(x) && isfinite(y)) { *dx = x; *dy = y; }
    else scaled_delta(x1, x2, dx, dy, y1, y2);
}

MvResult mv_direction(double x1, double y1, double x2, double y2, double *dx, double *dy)
{
    if (!finite3(x1, y1, x2) || !isfinite(y2) || !dx || !dy || dx == dy)
        return MV_INVALID_ARGUMENT;
    double x, y;
    coordinate_delta(x1, y1, x2, y2, &x, &y);
    double scale = fmax(fabs(x), fabs(y));
    if (scale == 0) {
        *dx = 0;
        *dy = 0;
    } else {
        x /= scale;
        y /= scale;
        double length = hypot(x, y);
        *dx = x / length;
        *dy = y / length;
    }
    return MV_OK;
}

MvResult mv_angle_between(double x1, double y1, double x2, double y2, double *out)
{
    if (!finite3(x1, y1, x2) || !isfinite(y2) || !out)
        return MV_INVALID_ARGUMENT;
    double dx, dy;
    coordinate_delta(x1, y1, x2, y2, &dx, &dy);
    if (dx == 0 && dy == 0) return output(0, out);
    return mv_normalize_angle(atan2(dy, dx) * (180.0 / 3.14159265358979323846), out);
}

MvResult mv_process_move(MvContext *ctx, MvProcessRef process, double dx, double dy)
{
    if (!isfinite(dx) || !isfinite(dy)) return MV_INVALID_ARGUMENT;
    double x, y;
    MvResult result = mv_process_position(ctx, process, &x, &y);
    if (result != MV_OK) return result;
    x += dx; y += dy;
    if (!isfinite(x) || !isfinite(y)) return MV_OVERFLOW;
    return mv_process_set_position(ctx, process, x, y);
}

MvResult mv_process_advance(MvContext *ctx, MvProcessRef process, double distance,
                            const double *angle_override)
{
    if (!isfinite(distance) || (angle_override && !isfinite(*angle_override))) return MV_INVALID_ARGUMENT;
    double angle, dx, dy;
    MvResult result = angle_override ? MV_OK : mv_process_angle(ctx, process, &angle);
    if (result != MV_OK) return result;
    if (angle_override) angle = *angle_override;
    result = mv_displacement(angle, distance, &dx, &dy);
    return result == MV_OK ? mv_process_move(ctx, process, dx, dy) : result;
}

MvResult mv_process_move_towards(MvContext *ctx, MvProcessRef process,
                                 double target_x, double target_y, double maximum_delta)
{
    if (!finite3(target_x, target_y, maximum_delta) || maximum_delta < 0) return MV_INVALID_ARGUMENT;
    double x, y, dx, dy;
    MvResult result = mv_process_position(ctx, process, &x, &y);
    if (result != MV_OK) return result;
    if (maximum_delta == 0) return MV_OK;
    result = mv_direction(x, y, target_x, target_y, &dx, &dy);
    if (result != MV_OK || (dx == 0 && dy == 0)) return result;
    double distance;
    result = mv_distance(x, y, target_x, target_y, &distance);
    if (result != MV_OK) {
        /* An unrepresentable distance is necessarily greater than a finite step. */
        distance = maximum_delta;
    } else if (distance <= maximum_delta) {
        return mv_process_set_position(ctx, process, target_x, target_y);
    }
    double step = fmin(distance, maximum_delta);
    return mv_process_move(ctx, process, dx * step, dy * step);
}

MvResult mv_process_turn(MvContext *ctx, MvProcessRef process, double delta)
{
    if (!isfinite(delta)) return MV_INVALID_ARGUMENT;
    double angle;
    MvResult result = mv_process_angle(ctx, process, &angle);
    if (result != MV_OK) return result;
    double next = angle + delta;
    if (!isfinite(next)) return MV_OVERFLOW;
    return mv_process_set_angle(ctx, process, next);
}

MvResult mv_process_turn_towards(MvContext *ctx, MvProcessRef process,
                                 double target_x, double target_y,
                                 const double *maximum_delta)
{
    if (!isfinite(target_x) || !isfinite(target_y) ||
        (maximum_delta && (!isfinite(*maximum_delta) || *maximum_delta < 0)))
        return MV_INVALID_ARGUMENT;
    double x, y;
    MvResult result = mv_process_position(ctx, process, &x, &y);
    if (result != MV_OK) return result;
    double target_angle;
    result = mv_angle_between(x, y, target_x, target_y, &target_angle);
    if (result != MV_OK || (x == target_x && y == target_y)) return result;
    double angle, next;
    result = mv_process_angle(ctx, process, &angle);
    if (result != MV_OK) return result;
    if (!maximum_delta) {
        result = mv_normalize_angle(target_angle, &next);
    } else {
        result = mv_angle_towards(angle, target_angle, *maximum_delta, &next);
    }
    return result == MV_OK ? mv_process_set_angle(ctx, process, next) : result;
}
