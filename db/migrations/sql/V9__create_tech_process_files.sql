-- V9: файлы версий техпроцесса.
-- Взаимодействие:
-- - Требует public.tech_process_versions из V8 (version_id FK).
-- - Хранит MinIO-ссылки (bucket/object_key) и роль файла для каждой версии.
CREATE TABLE IF NOT EXISTS public.tech_process_files (
    -- id: первичный ключ файла
    id BIGSERIAL PRIMARY KEY,

    -- version_id: ссылка на версию техпроцесса
    version_id BIGINT NOT NULL REFERENCES public.tech_process_versions(id) ON DELETE CASCADE,

    -- роль файла (kompas_source, pdf_view, attachment и т.п.)
    file_role TEXT NOT NULL,

    -- ссылка на файл в MinIO
    bucket TEXT NOT NULL,
    object_key TEXT NOT NULL,
    filename_original TEXT NULL,
    mime_type TEXT NULL,
    size_bytes BIGINT NULL,

    -- основной файл внутри роли
    is_primary BOOLEAN NOT NULL DEFAULT false,

    -- служебные поля
    notes TEXT NULL,

    -- soft delete
    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    -- временные метки
    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),

    CONSTRAINT tech_process_files_size_nonnegative_chk
      CHECK (size_bytes IS NULL OR size_bytes >= 0)
);

CREATE INDEX IF NOT EXISTS idx_tech_process_files_version_id
    ON public.tech_process_files (version_id);

CREATE INDEX IF NOT EXISTS idx_tech_process_files_version_role
    ON public.tech_process_files (version_id, file_role);

-- в рамках одной версии и роли может быть только один активный primary-файл
CREATE UNIQUE INDEX IF NOT EXISTS ux_tech_process_files_primary_per_role_active
    ON public.tech_process_files (version_id, file_role)
    WHERE is_primary = true AND is_deleted = false;

CREATE INDEX IF NOT EXISTS idx_tech_process_files_soft_delete
    ON public.tech_process_files (is_deleted, deleted_at);
