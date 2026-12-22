// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//
// Functions that pass and give structs by value, for testing that the
// compiler follows the C rules for them.  Each shape is handled differently:
// in memory, in integer registers, in float registers, or in both

// More than 16 bytes: in memory
struct Big {
	long long a;
	long long b;
	long long c;
	double d;
};

struct Big make_big( long long a ) {
	struct Big result = { a, a * 2, a * 3, (double)a / 2.0 };
	return result;
}

long long sum_big( struct Big value ) {
	return value.a + value.b + value.c + (long long)( value.d * 2.0 );
}

// An integer and a float in the first 8 bytes, a double in the second
struct Mixed {
	int i;
	float f;
	double d;
};

struct Mixed make_mixed( int i ) {
	struct Mixed result = { i, (float)i + 0.5f, (double)i * 3.0 };
	return result;
}

double sum_mixed( struct Mixed value ) {
	return (double)value.i + (double)value.f + value.d;
}

// 3 bytes
struct Small3 {
	unsigned char a;
	unsigned char b;
	unsigned char c;
};

struct Small3 make_small3( unsigned char a ) {
	struct Small3 result = { a, (unsigned char)( a + 1 ), (unsigned char)( a + 2 ) };
	return result;
}

int sum_small3( struct Small3 value ) {
	return value.a * 10000 + value.b * 100 + value.c;
}

// Three floats: two in one register and one in the next on x86-64, and
// three float registers on AArch64
struct Floats3 {
	float a;
	float b;
	float c;
};

struct Floats3 make_floats3( float a ) {
	struct Floats3 result = { a, a * 2.0f, a * 3.0f };
	return result;
}

float sum_floats3( struct Floats3 value, int scale ) {
	return ( value.a + value.b + value.c ) * (float)scale;
}

// An array of four floats: two registers of two floats on x86-64, and four
// float registers on AArch64
struct Quad {
	float v[4];
};

struct Quad make_quad( float a ) {
	struct Quad result = { { a, a * 2.0f, a * 3.0f, a * 4.0f } };
	return result;
}

float weigh_quad( struct Quad value ) {
	return value.v[0] + value.v[1] * 10.0f + value.v[2] * 100.0f + value.v[3] * 1000.0f;
}

// An array argument is a pointer to its first element
long long sum_ints( int const *values, int count ) {
	long long result = 0;
	for( int n = 0; n < count; ++n ) {
		result += values[n];
	}
	return result;
}

// C function pointers, called back with numbers of each kind
long long apply_twice( long long ( *f )( long long ), long long value ) {
	return f( f( value ) );
}

double fold_doubles( double ( *f )( double, double ), double const *values, int count ) {
	double result = values[0];
	for( int n = 1; n < count; ++n ) {
		result = f( result, values[n] );
	}
	return result;
}

// Narrow integers and a bool, which C extends
int count_matching( _Bool ( *matches )( signed char ), signed char from, signed char to ) {
	int result = 0;
	for( int n = from; n <= to; ++n ) {
		result += matches( (signed char)n ) ? 1 : 0;
	}
	return result;
}

int call_each( void ( *f )( int ), int count ) {
	for( int n = 0; n < count; ++n ) {
		f( n );
	}
	return count;
}
