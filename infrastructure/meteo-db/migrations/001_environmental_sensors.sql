-- Ejecutar con psql -v ON_ERROR_STOP=1 sobre la base meteorológica existente.
BEGIN;
SET LOCAL lock_timeout = '5s';

DO $$
DECLARE
    ts_version text;
BEGIN
    SELECT extversion INTO STRICT ts_version FROM pg_extension WHERE extname = 'timescaledb';
    IF string_to_array(split_part(ts_version, '-', 1), '.')::int[] < ARRAY[2, 1] THEN
        RAISE EXCEPTION 'Se requiere TimescaleDB >= 2.1 para ampliar tablas comprimidas';
    END IF;
    IF NOT EXISTS (
        SELECT 1 FROM timescaledb_information.hypertables
        WHERE hypertable_schema = 'public' AND hypertable_name = 'env_metrics'
    ) THEN
        RAISE EXCEPTION 'Se esperaba la hypertable public.env_metrics';
    END IF;
END $$;

-- TimescaleDB propaga las columnas anulables a los chunks, incluidos los
-- comprimidos. Se conservan los jobs, la clave de idempotencia y env_hourly.
ALTER TABLE public.env_metrics
    ADD COLUMN IF NOT EXISTS rain_raw INTEGER,
    ADD COLUMN IF NOT EXISTS rain_detected BOOLEAN,
    ADD COLUMN IF NOT EXISTS battery_voltage_v FLOAT8;

-- IF NOT EXISTS no detecta una columna previa incompatible. En ese caso,
-- abortar la transacción completa antes de actualizar el consumer.
DO $$
BEGIN
    IF (SELECT count(*) FROM pg_attribute
        WHERE attrelid = 'public.env_metrics'::regclass
          AND NOT attisdropped AND NOT attnotnull AND NOT atthasdef
          AND (attname, atttypid) IN (
              ('rain_raw', 'integer'::regtype),
              ('rain_detected', 'boolean'::regtype),
              ('battery_voltage_v', 'double precision'::regtype)
          )) <> 3 THEN
        RAISE EXCEPTION 'Columnas de sensores incompatibles en env_metrics';
    END IF;
END $$;
COMMIT;
