-- Разрешает одинаковый process_code у нескольких техпроцессов одной детали.
ALTER TABLE IF EXISTS public.tech_process_catalog
    DROP CONSTRAINT IF EXISTS tech_process_catalog_detail_code_uniq;
