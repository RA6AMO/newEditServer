-- V7: чертежи деталей (1:N) и кэш-счетчик количества чертежей.
-- Взаимодействие:
-- - Требует public.details_catalog из V5.
-- - Поддерживает details_catalog.detail_drawings_count через триггер при INSERT/UPDATE/DELETE.
CREATE TABLE IF NOT EXISTS public.detail_drawings (
    -- id: первичный ключ чертежа
    id BIGSERIAL PRIMARY KEY,

    -- detail_id: ссылка на деталь
    detail_id BIGINT NOT NULL REFERENCES public.details_catalog(id) ON DELETE CASCADE,

    -- базовая идентификация чертежа
    drawing_code TEXT NULL,
    drawing_name TEXT NULL,
    revision TEXT NOT NULL,
    version_num INTEGER NOT NULL DEFAULT 1,
    status TEXT NOT NULL DEFAULT 'draft',

    -- ссылка на файл в MinIO
    bucket TEXT NOT NULL,
    object_key TEXT NOT NULL,
    filename_original TEXT NULL,
    mime_type TEXT NULL,
    size_bytes BIGINT NULL,

    -- даты действия и пояснения
    effective_from TIMESTAMPTZ NULL,
    effective_to TIMESTAMPTZ NULL,
    change_reason TEXT NULL,
    notes TEXT NULL,

    -- soft delete
    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    -- временные метки
    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),

    CONSTRAINT detail_drawings_version_positive_chk
      CHECK (version_num > 0),
    CONSTRAINT detail_drawings_file_size_nonnegative_chk
      CHECK (size_bytes IS NULL OR size_bytes >= 0),
    CONSTRAINT detail_drawings_dates_chk
      CHECK (effective_to IS NULL OR effective_from IS NULL OR effective_to > effective_from)
);

CREATE INDEX IF NOT EXISTS idx_detail_drawings_detail_id
    ON public.detail_drawings (detail_id);

CREATE INDEX IF NOT EXISTS idx_detail_drawings_detail_status
    ON public.detail_drawings (detail_id, status);

CREATE INDEX IF NOT EXISTS idx_detail_drawings_soft_delete
    ON public.detail_drawings (is_deleted, deleted_at);

-- Trigger function: sync_detail_drawings_count
-- Что делает:
-- - AFTER INSERT:
--   пересчитывает и записывает актуальное количество НЕ удаленных (is_deleted=false)
--   чертежей для NEW.detail_id в details_catalog.detail_drawings_count.
-- - AFTER UPDATE:
--   если чертеж перенесли на другую деталь (detail_id изменился), пересчитывает счетчик
--   и для OLD.detail_id, и для NEW.detail_id.
--   В остальных случаях пересчитывает счетчик для NEW.detail_id.
-- - AFTER DELETE:
--   пересчитывает счетчик для OLD.detail_id.
-- Зачем нужен:
-- - Поддерживает кэш-поле detail_drawings_count без ручной логики на уровне приложения.
CREATE OR REPLACE FUNCTION public.sync_detail_drawings_count()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    UPDATE public.details_catalog d
       SET detail_drawings_count = (
         SELECT COUNT(*)::BIGINT
           FROM public.detail_drawings x
          WHERE x.detail_id = NEW.detail_id
            AND x.is_deleted = false
       )
     WHERE d.id = NEW.detail_id;
    RETURN NEW;
  END IF;

  IF (TG_OP = 'UPDATE') THEN
    IF (NEW.detail_id <> OLD.detail_id) THEN
      UPDATE public.details_catalog d
         SET detail_drawings_count = (
           SELECT COUNT(*)::BIGINT
             FROM public.detail_drawings x
            WHERE x.detail_id = OLD.detail_id
              AND x.is_deleted = false
         )
       WHERE d.id = OLD.detail_id;
    END IF;

    UPDATE public.details_catalog d
       SET detail_drawings_count = (
         SELECT COUNT(*)::BIGINT
           FROM public.detail_drawings x
          WHERE x.detail_id = NEW.detail_id
            AND x.is_deleted = false
       )
     WHERE d.id = NEW.detail_id;

    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    UPDATE public.details_catalog d
       SET detail_drawings_count = (
         SELECT COUNT(*)::BIGINT
           FROM public.detail_drawings x
          WHERE x.detail_id = OLD.detail_id
            AND x.is_deleted = false
       )
     WHERE d.id = OLD.detail_id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_detail_drawings_count ON public.detail_drawings;

-- Trigger: trg_sync_detail_drawings_count
-- Точка срабатывания: AFTER INSERT OR UPDATE OR DELETE ON public.detail_drawings
-- Назначение:
-- - После любого изменения в detail_drawings синхронизирует кэш-счетчик
--   details_catalog.detail_drawings_count.
CREATE TRIGGER trg_sync_detail_drawings_count
AFTER INSERT OR UPDATE OR DELETE ON public.detail_drawings
FOR EACH ROW
EXECUTE FUNCTION public.sync_detail_drawings_count();
